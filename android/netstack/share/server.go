// Package share exposes only entries returned by the host's directory picker.
package share

import (
	"archive/zip"
	"crypto/rand"
	"crypto/subtle"
	_ "embed"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"mime"
	"net"
	"net/http"
	"net/netip"
	"os"
	"path"
	"strings"
	"sync"
	"time"
)

//go:embed visitor.html
var page []byte

//go:embed brand.svg
var brand []byte

type Entry struct {
	Modified       int64
	Capacity, Free uint64
	Name           string
	Dir            bool
	Size           int64
	ID             string
}
type Storage interface {
	List(string) ([]Entry, error)
	Open(string) (*os.File, error)
	Create(string) (*os.File, func(bool) error, error)
}
type Config struct {
	Address, Password          string
	Upload                     bool
	DurationSeconds            int
	Generated, IncludePassword bool
}
type transfer struct {
	Name, Client, State string
	Bytes               int64
	Started             int64
}
type Status struct {
	ExpiresAt         int64
	TemporaryPassword string `json:",omitempty"`
	IncludePassword   bool
	LocalURL          string
	URL               string
	Upload            bool
	Online            int
	Transfers         []transfer
}
type Server struct {
	expiresAt                  int64
	timer                      *time.Timer
	closeOnce                  sync.Once
	generated, includePassword bool
	local                      string
	mu                         sync.Mutex
	http                       *http.Server
	files                      Storage
	network                    netip.Prefix
	base, host, pass, cookie   string
	upload                     bool
	entries                    map[string]Entry
	keys                       map[string]string
	clients                    map[string]time.Time
	attempts                   map[string]time.Time
	history                    []*transfer
	slots                      chan struct{}
	searches                   chan struct{}
	stopping                   bool
	writes                     sync.WaitGroup
}

func token() string { var b [16]byte; rand.Read(b[:]); return hex.EncodeToString(b[:]) }
func Start(c Config, files Storage) (*Server, error) {
	if c.DurationSeconds < 0 || c.DurationSeconds > 24*60*60 {
		return nil, fmt.Errorf("分享时长不能超过 24 小时")
	}
	p, e := netip.ParsePrefix(c.Address)
	localOnly := c.Address == "127.0.0.1/32"
	if e != nil || !p.Addr().Is4() || (!p.Addr().IsPrivate() && !localOnly) || p.Bits() < 8 {
		return nil, fmt.Errorf("请选择私有 IPv4 局域网地址")
	}
	l, e := net.Listen("tcp4", p.Addr().String()+":0")
	if e != nil {
		return nil, e
	}
	s := newServer(c, files, p, l.Addr().String())
	if localOnly {
		s.local = s.host
	} else {
		local, err := net.Listen("tcp4", "127.0.0.1:0")
		if err != nil {
			l.Close()
			return nil, err
		}
		s.local = local.Addr().String()
		go s.http.Serve(local)
	}
	go s.http.Serve(l)
	if c.DurationSeconds > 0 {
		d := time.Duration(c.DurationSeconds) * time.Second
		s.mu.Lock()
		s.expiresAt = time.Now().Add(d).UnixMilli()
		s.timer = time.AfterFunc(d, s.Stop)
		s.mu.Unlock()
	}
	return s, nil
}
func newServer(c Config, f Storage, p netip.Prefix, host string) *Server {
	s := &Server{generated: c.Generated, includePassword: c.Generated && c.IncludePassword, network: p, files: f, host: host, base: "/" + token() + "/", pass: c.Password, cookie: token(), upload: c.Upload, searches: make(chan struct{}, 2),
		entries: map[string]Entry{"": {Dir: true}}, keys: map[string]string{}, clients: map[string]time.Time{}, attempts: map[string]time.Time{}, slots: make(chan struct{}, 8)}
	s.http = &http.Server{Handler: s, ReadHeaderTimeout: 8 * time.Second, IdleTimeout: 30 * time.Second, ReadTimeout: 2 * time.Hour, WriteTimeout: 2 * time.Hour, MaxHeaderBytes: 16384}
	return s
}
func (s *Server) Stop() {
	s.closeOnce.Do(s.shutdown)
}
func (s *Server) Expired() bool {
	s.mu.Lock()
	defer s.mu.Unlock()
	return s.stopping || (s.expiresAt != 0 && time.Now().UnixMilli() >= s.expiresAt)
}
func (s *Server) shutdown() {
	s.mu.Lock()
	s.stopping = true
	if s.timer != nil {
		s.timer.Stop()
	}
	s.mu.Unlock()
	s.http.Close()
	// Let interrupted writers remove their partial files before releasing the root.
	done := make(chan struct{})
	go func() { s.writes.Wait(); close(done) }()
	select {
	case <-done:
	case <-time.After(time.Second):
	}
}
func (s *Server) Status() Status {
	s.mu.Lock()
	defer s.mu.Unlock()
	t := Status{URL: "http://" + s.host + s.base, Upload: s.upload}
	t.ExpiresAt = s.expiresAt
	// Status is confined to the local control channel. Never echo manual passwords.
	if s.generated {
		t.TemporaryPassword = s.pass
		t.IncludePassword = s.includePassword
	}
	if s.local != "" {
		t.LocalURL = "http://" + s.local + s.base
	}
	for ip, last := range s.clients {
		if time.Since(last) < 45*time.Second {
			t.Online++
		} else {
			delete(s.clients, ip)
		}
	}
	for _, r := range s.history {
		t.Transfers = append(t.Transfers, *r)
	}
	return t
}
func (s *Server) track(ip, name, state string) func(int64, bool, bool) {
	r := &transfer{Client: ip, Name: name, State: state, Started: time.Now().UnixMilli()}
	s.mu.Lock()
	s.history = append([]*transfer{r}, s.history...)
	if len(s.history) > 30 {
		s.history = s.history[:30]
	}
	s.mu.Unlock()
	return func(n int64, done, ok bool) {
		s.mu.Lock()
		defer s.mu.Unlock()
		r.Bytes += n
		if done {
			if ok {
				r.State = "已完成"
			} else {
				r.State = "已中断"
			}
		}
	}
}

type progress struct {
	io.Writer
	tick func(int64, bool, bool)
}

func (p progress) Write(b []byte) (int, error) {
	n, e := p.Writer.Write(b)
	p.tick(int64(n), false, false)
	return n, e
}

type response struct {
	http.ResponseWriter
	out    progress
	failed bool
}

func (w *response) WriteHeader(code int) {
	if code >= 400 {
		w.failed = true
	}
	w.ResponseWriter.WriteHeader(code)
}
func (w *response) Write(b []byte) (int, error) {
	n, e := w.out.Write(b)
	if e != nil {
		w.failed = true
	}
	return n, e
}
func safe(name string) bool {
	if name == "" || len(name) > 220 || strings.HasPrefix(name, ".") || strings.TrimSpace(name) != name || strings.HasSuffix(name, ".") || strings.ContainsAny(name, "/\\:*?\"<>|") {
		return false
	}
	for _, c := range name {
		if c < 32 || c == 127 {
			return false
		}
	}
	return true
}
func (s *Server) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	if s.Expired() {
		http.NotFound(w, r)
		return
	}
	h := w.Header()
	h.Set("Cache-Control", "no-store")
	h.Set("X-Content-Type-Options", "nosniff")
	h.Set("Referrer-Policy", "no-referrer")
	h.Set("Content-Security-Policy", "default-src 'none'; img-src 'self'; media-src 'self'; connect-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'")
	ip, _, _ := net.SplitHostPort(r.RemoteAddr)
	a, e := netip.ParseAddr(ip)
	local := s.local != "" && r.Host == s.local && a.IsLoopback()
	lan := s.network.Contains(a) && a.IsPrivate() && r.Host == s.host
	if addr, ok := r.Context().Value(http.LocalAddrContextKey).(net.Addr); ok && addr.String() != r.Host {
		http.NotFound(w, r)
		return
	}
	if e != nil || !(local || lan) || !strings.HasPrefix(r.URL.Path, s.base) {
		http.NotFound(w, r)
		return
	}
	op := strings.TrimPrefix(r.URL.Path, s.base)
	deny := func(code int) { http.Error(w, http.StatusText(code), code) }
	read := r.Method == "GET" || r.Method == "HEAD"
	if !read && (r.Method != "POST" || r.Header.Get("X-Kitewifi") != "1" || r.Header.Get("Origin") != "http://"+r.Host || (op != "login" && (op != "upload" || !s.upload))) {
		deny(403)
		return
	}
	if op == "brand.svg" && read {
		h.Set("Content-Type", "image/svg+xml")
		w.Write(brand)
		return
	}
	if op == "" && read {
		h.Set("Content-Type", "text/html; charset=utf-8")
		w.Write(page)
		return
	}
	if op == "login" && !read {
		s.mu.Lock()
		last := s.attempts[ip]
		if time.Since(last) < time.Second {
			s.mu.Unlock()
			deny(429)
			return
		}
		s.attempts[ip] = time.Now()
		s.mu.Unlock()
		b, err := io.ReadAll(http.MaxBytesReader(w, r.Body, 512))
		if err != nil || subtle.ConstantTimeCompare(b, []byte(s.pass)) != 1 {
			deny(401)
			return
		}
		http.SetCookie(w, &http.Cookie{Name: "kw", Value: s.cookie, Path: s.base, HttpOnly: true, SameSite: http.SameSiteStrictMode})
		w.WriteHeader(204)
		return
	}
	if s.pass != "" {
		c, e := r.Cookie("kw")
		if e != nil || c.Value != s.cookie {
			deny(401)
			return
		}
	}
	s.mu.Lock()
	s.clients[ip] = time.Now()
	entry, found := s.entries[r.URL.Query().Get("id")]
	s.mu.Unlock()
	if op == "ping" && read {
		w.WriteHeader(204)
		return
	}
	select {
	case s.slots <- struct{}{}:
		defer func() { <-s.slots }()
	default:
		deny(503)
		return
	}
	switch {
	case op == "zip" && r.Method == "GET":
		ids := r.URL.Query()["id"]
		if len(ids) == 0 || len(ids) > 150 {
			deny(400)
			return
		}
		files := make([]Entry, 0, len(ids))
		s.mu.Lock()
		for _, id := range ids {
			f, ok := s.entries[id]
			if !ok || f.Dir || !safe(f.Name) {
				s.mu.Unlock()
				deny(400)
				return
			}
			files = append(files, f)
		}
		s.mu.Unlock()
		h.Set("Content-Disposition", "attachment; filename=kitewifi.zip")
		h.Set("Content-Type", "application/zip")
		tick := s.track(ip, "kitewifi.zip", "下载中")
		z := zip.NewWriter(progress{w, tick})
		ok := false
		defer func() { tick(0, true, ok) }()
		for i, item := range files {
			f, err := s.files.Open(item.ID)
			if err != nil {
				panic(http.ErrAbortHandler)
			}
			dst, err := z.CreateHeader(&zip.FileHeader{Name: fmt.Sprintf("%03d-%s", i+1, item.Name), Method: zip.Store})
			if err == nil {
				_, err = io.Copy(dst, f)
			}
			f.Close()
			if err != nil {
				panic(http.ErrAbortHandler)
			}
		}
		ok = z.Close() == nil
	case op == "search" && r.Method == "GET" && found && entry.Dir:
		s.search(w, r, entry)
	case op == "list" && read && found && entry.Dir:
		rows, err := s.files.List(entry.ID)
		if err != nil {
			deny(403)
			return
		}
		for i, f := range rows {
			item, ok := s.expose(f)
			if !ok {
				deny(507)
				return
			}
			rows[i] = item
		}
		h.Set("Content-Type", "application/json")
		json.NewEncoder(w).Encode(map[string]any{"files": rows, "upload": s.upload})
	case op == "file" && read && found && !entry.Dir:
		f, err := s.files.Open(entry.ID)
		if err != nil {
			deny(404)
			return
		}
		defer f.Close()
		typ := map[string]string{".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg", ".webp": "image/webp", ".gif": "image/gif", ".mp4": "video/mp4", ".webm": "video/webm", ".mp3": "audio/mpeg", ".wav": "audio/wav", ".ogg": "audio/ogg"}[strings.ToLower(path.Ext(entry.Name))]
		if typ == "" || r.URL.Query().Get("preview") != "1" {
			typ = "application/octet-stream"
			h.Set("Content-Disposition", mime.FormatMediaType("attachment", map[string]string{"filename": entry.Name}))
		}
		h.Set("Content-Type", typ)
		if r.Method == "HEAD" {
			http.ServeContent(w, r, entry.Name, time.Time{}, f)
			return
		}
		tick := s.track(ip, entry.Name, "下载中")
		out := &response{w, progress{w, tick}, false}
		http.ServeContent(out, r, entry.Name, time.Time{}, f)
		tick(0, true, !out.failed && r.Context().Err() == nil)
	case op == "upload" && !read && s.upload:
		s.mu.Lock()
		if s.stopping {
			s.mu.Unlock()
			deny(403)
			return
		}
		s.writes.Add(1)
		s.mu.Unlock()
		defer s.writes.Done()
		name := r.URL.Query().Get("name")
		if !safe(name) {
			deny(400)
			return
		}
		if r.ContentLength < 0 || r.ContentLength > 4<<30 {
			deny(413)
			return
		}
		f, finish, err := s.files.Create(name)
		if err != nil {
			deny(409)
			return
		}
		tick := s.track(ip, name, "上传中")
		n, err := io.Copy(progress{f, tick}, r.Body)
		closed := f.Close()
		ok := err == nil && closed == nil && n == r.ContentLength && r.Context().Err() == nil
		if finish(ok) != nil {
			ok = false
		}
		tick(0, true, ok)
		if !ok {
			deny(500)
			return
		}
		w.WriteHeader(201)
	default:
		deny(404)
	}
}
