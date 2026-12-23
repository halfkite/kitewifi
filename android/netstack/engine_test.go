package main

import (
	"bytes"
	"context"
	"io"
	"net"
	"net/netip"
	"testing"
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
)

type virtualTun struct {
	ctx    context.Context
	cancel context.CancelFunc
	link   *channel.Endpoint
	proto  tcpip.NetworkProtocolNumber
}

func (v virtualTun) Read(b []byte) (int, error) {
	pkt := v.link.ReadContext(v.ctx)
	if pkt == nil {
		return 0, io.EOF
	}
	defer pkt.DecRef()
	view := pkt.ToView()
	defer view.Release()
	return copy(b, view.AsSlice()), nil
}
func (v virtualTun) Write(b []byte) (int, error) {
	pkt := stack.NewPacketBuffer(stack.PacketBufferOptions{Payload: buffer.MakeWithData(bytes.Clone(b))})
	defer pkt.DecRef()
	v.link.InjectInbound(v.proto, pkt)
	return len(b), nil
}
func (v virtualTun) Close() error { v.cancel(); return nil }

type localHost struct {
	t                *testing.T
	target, src, dst string
	uid              int
	blocked          bool
}

func (h localHost) owner(proto int, src, dst netip.AddrPort) int {
	if src.Addr().String() != h.src || dst.Addr().String() != h.dst || dst.Port() != 1234 {
		h.t.Errorf("bad mapping %v -> %v", src, dst)
	}
	return h.uid
}
func (h localHost) dial(ctx context.Context, proto, dst string) (net.Conn, error) {
	if h.blocked {
		h.t.Error("blocked application reached upstream")
	}
	return protectedDial(ctx, proto, h.target, func(int) bool { return true })
}
func TestTunnel(t *testing.T) {
	for _, name := range []string{"tcp4", "tcp6", "udp4", "udp6", "blocked", "unknown"} {
		t.Run(name, func(t *testing.T) {
			ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
			defer cancel()
			link := channel.New(128, 1500, "")
			defer link.Close()
			s := stack.New(stack.Options{NetworkProtocols: []stack.NetworkProtocolFactory{ipv4.NewProtocol, ipv6.NewProtocol},
				TransportProtocols: []stack.TransportProtocolFactory{tcp.NewProtocol, udp.NewProtocol}})
			defer s.Close()
			h := localHost{t: t, src: "10.211.0.1", dst: "192.0.2.8", uid: 10001, blocked: name == "blocked" || name == "unknown"}
			if name == "unknown" {
				h.uid = -1
			}
			proto := ipv4.ProtocolNumber
			if name == "tcp6" || name == "udp6" {
				h.src = "fd6b:7769:6669::1"
				h.dst = "2001:db8::8"
				proto = ipv6.ProtocolNumber
			}
			if err := s.CreateNIC(1, link); err != nil {
				t.Fatal(err)
			}
			addr := func(ip string) tcpip.Address { return tcpip.AddrFromSlice(netip.MustParseAddr(ip).AsSlice()) }
			if err := s.AddProtocolAddress(1, tcpip.ProtocolAddress{Protocol: proto, AddressWithPrefix: addr(h.src).WithPrefix()}, stack.AddressProperties{}); err != nil {
				t.Fatal(err)
			}
			s.SetRouteTable([]tcpip.Route{{Destination: header.IPv4EmptySubnet, NIC: 1}, {Destination: header.IPv6EmptySubnet, NIC: 1}})
			datagram := name == "udp4" || name == "udp6"
			if datagram {
				listener, err := net.ListenPacket("udp4", "127.0.0.1:0")
				if err != nil {
					t.Fatal(err)
				}
				defer listener.Close()
				h.target = listener.LocalAddr().String()
				go func() {
					b := make([]byte, 2048)
					n, from, err := listener.ReadFrom(b)
					if err == nil {
						listener.WriteTo(b[:n], from)
					}
				}()
			} else {
				listener, err := net.Listen("tcp4", "127.0.0.1:0")
				if err != nil {
					t.Fatal(err)
				}
				defer listener.Close()
				h.target = listener.Addr().String()
				go func() {
					c, err := listener.Accept()
					if err == nil {
						defer c.Close()
						io.Copy(c, c)
					}
				}()
			}
			e, err := start(virtualTun{ctx, cancel, link, proto}, Policy{Apps: map[int]Rule{10001: {Priority: 3, Block: name == "blocked", Up: .032, Down: .016}}}, h)
			if err != nil {
				t.Fatal(err)
			}
			defer e.stop()
			remote := tcpip.FullAddress{NIC: 1, Addr: addr(h.dst), Port: 1234}
			var c net.Conn
			if datagram {
				c, err = gonet.DialUDP(s, nil, &remote, proto)
			} else {
				c, err = gonet.DialContextTCP(ctx, s, remote, proto)
			}
			if h.blocked {
				if err == nil || ctx.Err() != nil {
					t.Fatalf("expected prompt rejection: %v", err)
				}
				if (name == "unknown") != (e.unknown.Load() == 1) {
					t.Fatal("wrong attribution status")
				}
				return
			}
			if err != nil {
				t.Fatal(err)
			}
			defer c.Close()
			c.SetDeadline(time.Now().Add(3 * time.Second))
			payload := bytes.Repeat([]byte("a"), 1000)
			startTime := time.Now()
			if _, err = c.Write(payload); err != nil {
				t.Fatal(err)
			}
			out := make([]byte, len(payload))
			if _, err = io.ReadFull(c, out); err != nil {
				t.Fatalf("echo %v %s", err, e.stats())
			}
			if !bytes.Equal(payload, out) || time.Since(startTime) < 350*time.Millisecond {
				t.Fatal("corrupt or unpaced")
			}
		})
	}
}

func TestRulesAndShares(t *testing.T) {
	for _, bad := range []string{"{}", "{\"apps\":{\"10001\":{\"priority\":6}}}", "{\"up\":-2,\"apps\":{\"10001\":{\"priority\":1}}}"} {
		if _, err := parse(bad); err == nil {
			t.Fatal("invalid policy accepted")
		}
	}
	s := newScheduler(0)
	high, low := &queue{weight: 16}, &queue{weight: 1}
	for _, q := range []*queue{high, low} {
		for range 200 {
			s.enqueue(request{1000, make(chan struct{}), context.Background(), q})
		}
	}
	for range 170 {
		if !s.dispatch(time.Now()) {
			t.Fatal("scheduler stalled")
		}
	}
	if len(high.waiting) != 40 || len(low.waiting) != 190 {
		t.Fatalf("shares %d %d", len(high.waiting), len(low.waiting))
	}
}
