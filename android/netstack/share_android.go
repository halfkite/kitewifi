package main

/*
#include <stdlib.h>
char* shareStorage(char*);
*/
import "C"
import (
	"encoding/json"
	"errors"
	"kitewifi/netstack/share"
	"os"
	"sync"
	"unsafe"
)

var shareLock sync.Mutex
var activeShare *share.Server

type tree struct{ uri string }
type reply struct {
	Files []share.Entry
	FD    int
	Uri   string
	OK    bool
}

func (t tree) call(op, id string) (reply, error) {
	var result reply
	req, _ := json.Marshal([]string{op, t.uri, id})
	b := C.CString(string(req))
	defer C.free(unsafe.Pointer(b))
	raw := C.shareStorage(b)
	defer C.free(unsafe.Pointer(raw))
	if raw == nil || json.Unmarshal([]byte(C.GoString(raw)), &result) != nil || !result.OK {
		return result, errors.New("document provider failed")
	}
	return result, nil
}
func (t tree) List(id string) ([]share.Entry, error) { r, e := t.call("list", id); return r.Files, e }
func (t tree) Open(id string) (*os.File, error) {
	r, e := t.call("open", id)
	if e != nil {
		return nil, e
	}
	return os.NewFile(uintptr(r.FD), "download"), nil
}
func (t tree) Create(name string) (*os.File, func(bool) error, error) {
	r, e := t.call("create", name)
	if e != nil {
		return nil, nil, e
	}
	return os.NewFile(uintptr(r.FD), "upload"), func(ok bool) error {
		if ok {
			return nil
		}
		_, e := t.call("remove", r.Uri)
		return e
	}, nil
}

//export kwShare
func kwShare(raw *C.char) *C.char {
	shareLock.Lock()
	defer shareLock.Unlock()
	var c struct {
		share.Config
		Action, Uri string
	}
	if json.Unmarshal([]byte(C.GoString(raw)), &c) != nil {
		return C.CString("{}")
	}
	if activeShare != nil && (c.Action == "stop" || activeShare.Expired()) {
		activeShare.Stop()
		activeShare = nil
	}
	if c.Action == "start" && activeShare == nil {
		var e error
		activeShare, e = share.Start(c.Config, tree{c.Uri})
		if e != nil {
			return C.CString("{\"error\":\"无法监听，请检查网络地址\"}")
		}
	}
	if activeShare == nil {
		return C.CString("{}")
	}
	data, _ := json.Marshal(activeShare.Status())
	return C.CString(string(data))
}
