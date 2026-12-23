package main

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net"
	"net/netip"
	"sync/atomic"
	"syscall"
	"time"

	"gvisor.dev/gvisor/pkg/buffer"
	"gvisor.dev/gvisor/pkg/tcpip"
	"gvisor.dev/gvisor/pkg/tcpip/adapters/gonet"
	"gvisor.dev/gvisor/pkg/tcpip/header"
	"gvisor.dev/gvisor/pkg/tcpip/link/channel"
	"gvisor.dev/gvisor/pkg/tcpip/network/ipv4"
	"gvisor.dev/gvisor/pkg/tcpip/network/ipv6"
	"gvisor.dev/gvisor/pkg/tcpip/stack"
	"gvisor.dev/gvisor/pkg/tcpip/transport/tcp"
	"gvisor.dev/gvisor/pkg/tcpip/transport/udp"
	"gvisor.dev/gvisor/pkg/waiter"
)

type platform interface {
	owner(proto int, src, dst netip.AddrPort) int
	dial(context.Context, string, string) (net.Conn, error)
}

func protectedDial(ctx context.Context, proto, dst string, protect func(int) bool) (net.Conn, error) {
	d := net.Dialer{Timeout: 12 * time.Second, Control: func(_, _ string, raw syscall.RawConn) error {
		var ok bool
		if err := raw.Control(func(fd uintptr) { ok = protect(int(fd)) }); err != nil {
			return err
		}
		if !ok {
			return errors.New("VPN protect failed")
		}
		return nil
	}}
	return d.DialContext(ctx, proto, dst)
}

type engine struct {
	platform
	context.Context
	cancel          context.CancelFunc
	tun             io.ReadWriteCloser
	link            *channel.Endpoint
	stack           *stack.Stack
	apps            map[int]*meter
	sched           [2]*scheduler
	slots           chan struct{}
	unknown, failed atomic.Uint64
}

func start(tun io.ReadWriteCloser, p Policy, host platform) (*engine, error) {
	ctx, cancel := context.WithCancel(context.Background())
	e := &engine{platform: host, Context: ctx, cancel: cancel, tun: tun, apps: make(map[int]*meter),
		link: channel.New(512, 1500, ""), slots: make(chan struct{}, 1024)}
	for uid, r := range p.Apps {
		m := &meter{blocked: r.Block}
		for i, rate := range []float64{r.Up, r.Down} {
			m.buckets[i].rate = rate * 125000
			m.buckets[i].last = time.Now()
			m.buckets[i].weight = float64(int(1) << (5 - r.Priority))
		}
		e.apps[uid] = m
	}
	e.sched = [2]*scheduler{newScheduler(p.Up), newScheduler(p.Down)}
	s := stack.New(stack.Options{
		NetworkProtocols:   []stack.NetworkProtocolFactory{ipv4.NewProtocol, ipv6.NewProtocol},
		TransportProtocols: []stack.TransportProtocolFactory{tcp.NewProtocol, udp.NewProtocol},
	})
	e.stack = s
	if s.CreateNIC(1, e.link) != nil || s.SetSpoofing(1, true) != nil || s.SetPromiscuousMode(1, true) != nil {
		e.stop()
		return nil, errors.New("TUN NIC initialization failed")
	}
	s.SetRouteTable([]tcpip.Route{{Destination: header.IPv4EmptySubnet, NIC: 1}, {Destination: header.IPv6EmptySubnet, NIC: 1}})
	s.SetTransportProtocolHandler(tcp.ProtocolNumber, tcp.NewForwarder(s, 0, 512, e.acceptTCP).HandlePacket)
	s.SetTransportProtocolHandler(udp.ProtocolNumber, udp.NewForwarder(s, e.acceptUDP).HandlePacket)
	for _, sched := range e.sched {
		go sched.run(ctx)
	}
	go e.input()
	go e.output()
	return e, nil
}
func (e *engine) stop() {
	e.cancel()
	e.tun.Close()
	e.stack.Close()
	e.link.Close()
}
func (e *engine) input() {
	defer e.cancel()
	buf := make([]byte, 65535)
	for e.Err() == nil {
		n, err := e.tun.Read(buf)
		if err != nil {
			return
		}
		if n == 0 {
			continue
		}
		proto := ipv4.ProtocolNumber
		switch buf[0] >> 4 {
		case 4:
		case 6:
			proto = ipv6.ProtocolNumber
		default:
			continue
		}
		pkt := stack.NewPacketBuffer(stack.PacketBufferOptions{Payload: buffer.MakeWithData(append([]byte(nil), buf[:n]...))})
		e.link.InjectInbound(proto, pkt)
		pkt.DecRef()
	}
}
func (e *engine) output() {
	defer e.cancel()
	for e.Err() == nil {
		pkt := e.link.ReadContext(e.Context)
		if pkt == nil {
			return
		}
		v := pkt.ToView()
		pkt.DecRef()
		_, err := e.tun.Write(v.AsSlice())
		v.Release()
		if err != nil {
			return
		}
	}
}
func (e *engine) identify(id stack.TransportEndpointID, proto int) (*meter, string) {
	a, _ := netip.AddrFromSlice(id.RemoteAddress.AsSlice())
	b, _ := netip.AddrFromSlice(id.LocalAddress.AsSlice())
	dst := netip.AddrPortFrom(b, id.LocalPort)
	uid := e.owner(proto, netip.AddrPortFrom(a, id.RemotePort), dst)
	m := e.apps[uid]
	if m == nil {
		e.unknown.Add(1)
		return nil, ""
	}
	if m.blocked {
		return nil, ""
	}
	return m, dst.String()
}
func (e *engine) acceptTCP(r *tcp.ForwarderRequest) {
	m, dst := e.identify(r.ID(), 6)
	if m == nil {
		r.Complete(true)
		return
	}
	var w waiter.Queue
	ep, err := r.CreateEndpoint(&w)
	r.Complete(err != nil)
	if err == nil {
		e.connect(m, "tcp", dst, gonet.NewTCPConn(&w, ep))
	}
}
func (e *engine) acceptUDP(r *udp.ForwarderRequest) bool {
	id := r.ID()
	var w waiter.Queue
	ep, err := r.CreateEndpoint(&w)
	if err != nil {
		return false
	}
	local := gonet.NewUDPConn(&w, ep)
	go func() {
		m, dst := e.identify(id, 17)
		if m == nil {
			local.Close()
			return
		}
		e.connect(m, "udp", dst, local)
	}()
	return true
}
func (e *engine) connect(m *meter, proto, dst string, local net.Conn) {
	defer local.Close()
	select {
	case e.slots <- struct{}{}:
		defer func() { <-e.slots }()
	default:
		e.failed.Add(1)
		return
	}
	remote, err := e.dial(e.Context, proto, dst)
	if err != nil {
		e.failed.Add(1)
		return
	}
	defer remote.Close()
	ctx, cancel := context.WithCancel(e.Context)
	defer cancel()
	done := make(chan bool, 2)
	copyDir := func(d int, from, to net.Conn) {
		size := 16384
		if proto == "udp" {
			size = 65535
		} else if rate := m.buckets[d].rate; rate > 0 {
			size = max(512, min(size, int(rate/10)))
		}
		buf := make([]byte, size)
		for ctx.Err() == nil {
			if proto == "udp" {
				from.SetReadDeadline(time.Now().Add(60 * time.Second))
			}
			n, rerr := from.Read(buf)
			if n > 0 {
				if !e.sched[d].wait(ctx, &m.buckets[d], n) {
					break
				}
				wrote, werr := to.Write(buf[:n])
				m.bytes[d].Add(uint64(wrote))
				if werr != nil || wrote != n {
					break
				}
			}
			if rerr != nil {
				if rerr == io.EOF && proto == "tcp" {
					if half, ok := to.(interface{ CloseWrite() error }); ok {
						half.CloseWrite()
						done <- true
						return
					}
				}
				break
			}
		}
		done <- false
	}
	go copyDir(0, local, remote)
	go copyDir(1, remote, local)
	select {
	case <-ctx.Done():
	case half := <-done:
		if half {
			select {
			case <-ctx.Done():
			case <-done:
			case <-time.After(2 * time.Minute):
			}
		}
	}
}
func (e *engine) stats() string {
	rows := map[int][2]uint64{}
	for uid, m := range e.apps {
		rows[uid] = [2]uint64{m.bytes[0].Load(), m.bytes[1].Load()}
	}
	b, _ := json.Marshal(map[string]any{"running": e.Err() == nil, "unknown": e.unknown.Load(), "failed": e.failed.Load(), "rows": rows})
	return string(b)
}
func main() {}
