package main

/*
#include <stdlib.h>
int resolveOwner(int proto, const char *src, int sp, const char *dst, int dp);
int protectSocket(int fd);
*/
import "C"

import (
	"context"
	"net"
	"net/netip"
	"os"
	"sync"
	"syscall"
	"unsafe"
)

type androidHost struct{}

func (h androidHost) dial(ctx context.Context, proto, dst string) (net.Conn, error) {
	return protectedDial(ctx, proto, dst, h.protect)
}

func (androidHost) owner(proto int, src, dst netip.AddrPort) int {
	a, b := C.CString(src.Addr().String()), C.CString(dst.Addr().String())
	defer C.free(unsafe.Pointer(a))
	defer C.free(unsafe.Pointer(b))
	return int(C.resolveOwner(C.int(proto), a, C.int(src.Port()), b, C.int(dst.Port())))
}
func (androidHost) protect(fd int) bool { return C.protectSocket(C.int(fd)) == 1 }

var current *engine
var mu sync.Mutex

//export kwStop
func kwStop() {
	mu.Lock()
	defer mu.Unlock()
	if current != nil {
		current.stop()
		current = nil
	}
}

//export kwStart
func kwStart(fd C.int, raw *C.char) C.int {
	mu.Lock()
	defer mu.Unlock()
	if current != nil {
		current.stop()
		current = nil
	}
	p, err := parse(C.GoString(raw))
	if err != nil {
		return 1
	}
	dup, err := syscall.Dup(int(fd))
	if err != nil {
		return 2
	}
	syscall.CloseOnExec(dup)
	if syscall.SetNonblock(dup, true) != nil {
		syscall.Close(dup)
		return 3
	}
	tun := os.NewFile(uintptr(dup), "kitewifi-tun")
	current, err = start(tun, p, androidHost{})
	if err != nil {
		return 4
	}
	return 0
}

//export kwStats
func kwStats() *C.char {
	mu.Lock()
	defer mu.Unlock()
	if current == nil {
		return C.CString("{}")
	}
	return C.CString(current.stats())
}
