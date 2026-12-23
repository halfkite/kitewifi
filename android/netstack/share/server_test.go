package share

import (
	"encoding/json"
	"mime"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"os"
	"strings"
	"testing"
	"time"
)

type mock struct{ path string }

func (m mock) List(id string) ([]Entry, error) {
	return []Entry{{Name: "演示.mp4", ID: m.path, Size: 6}}, nil
}
func (m mock) Open(id string) (*os.File, error) { return os.Open(id) }
func (m mock) Create(name string) (*os.File, func(bool) error, error) {
	f, e := os.OpenFile(m.path+name, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	return f, func(ok bool) error {
		if !ok {
			return os.Remove(m.path + name)
		}
		return nil
	}, e
}
func TestLocalOnly(t *testing.T) {
	s, e := Start(Config{Address: "127.0.0.1/32"}, mock{"sample"})
	if e != nil {
		t.Fatal(e)
	}
	defer s.Stop()
	status := s.Status()
	if status.LocalURL != status.URL || !strings.HasPrefix(status.URL, "http://127.0.0.1:") {
		t.Fatal("unexpected endpoint")
	}
	r, e := http.Get(status.URL + "list")
	if e != nil {
		t.Fatal(e)
	}
	r.Body.Close()
	if r.StatusCode != 200 {
		t.Fatal(r.StatusCode)
	}
	req := httptest.NewRequest("GET", status.URL+"list", nil)
	req.RemoteAddr = "192.168.1.1:444"
	w := httptest.NewRecorder()
	s.ServeHTTP(w, req)
	if w.Code != 404 {
		t.Fatal("non-loopback access")
	}
}
func TestShareExpiry(t *testing.T) {
	c := Config{Address: "127.0.0.1/32", Password: "example", IncludePassword: true}
	for _, seconds := range []int{-1, 86401} {
		c.DurationSeconds = seconds
		if s, err := Start(c, mock{"sample"}); err == nil {
			s.Stop()
			t.Fatal("accepted invalid duration")
		}
	}
	c.DurationSeconds = 1
	s, err := Start(c, mock{"sample"})
	if err != nil {
		t.Fatal(err)
	}
	defer s.Stop()
	st := s.Status()
	if st.ExpiresAt <= time.Now().UnixMilli() || st.TemporaryPassword != "" || st.IncludePassword {
		t.Fatal("unexpected session metadata")
	}
	client := http.Client{Timeout: time.Second}
	r, err := client.Get(st.URL)
	if err != nil {
		t.Fatal(err)
	}
	r.Body.Close()
	time.Sleep(time.Until(time.UnixMilli(st.ExpiresAt)) + 250*time.Millisecond)
	if r, err = client.Get(st.URL); err == nil {
		r.Body.Close()
		t.Fatal("listener still open")
	}
	if !s.Expired() {
		t.Fatal("expired server still active")
	}
}
func TestShare(t *testing.T) {
	file := t.TempDir() + "/private-source"
	if e := os.WriteFile(file, []byte("abcdef"), 0600); e != nil {
		t.Fatal(e)
	}
	newSession := func(c Config) *Server {
		return newServer(c, mock{file}, netip.MustParsePrefix("192.168.2.1/24"), "192.168.2.1:5000")
	}
	s := newSession(Config{})
	var cookie *http.Cookie
	call := func(method, p string, status int, modify ...func(*http.Request)) *http.Response {
		r := httptest.NewRequest(method, s.Status().URL+p, strings.NewReader("abc"))
		r.RemoteAddr = "192.168.2.5:444"
		r.Header.Set("Origin", "http://"+s.host)
		r.Header.Set("X-Kitewifi", "1")
		if cookie != nil {
			r.AddCookie(cookie)
		}
		for _, change := range modify {
			change(r)
		}
		w := httptest.NewRecorder()
		s.ServeHTTP(w, r)
		if w.Code != status {
			t.Fatalf("%s %s: got %d, want %d", method, p, w.Code, status)
		}
		return w.Result()
	}
	if s.Status().Upload {
		t.Fatal("write enabled")
	}
	for _, method := range []string{"POST", "PUT", "DELETE", "PATCH", "MOVE", "MKCOL"} {
		call(method, "upload?name=test", 403)
	}
	if _, err := os.Stat(file + "test"); !os.IsNotExist(err) {
		t.Fatal("unexpected file")
	}
	call("GET", "list", 404, func(r *http.Request) { r.RemoteAddr = "192.168.3.2:123" })
	call("GET", "list", 404, func(r *http.Request) { r.Host = "other.test" })
	call("GET", "list", 404, func(r *http.Request) { r.URL.Path = "/api/quit" })
	call("GET", "file?id=../../secret", 404)
	var list struct{ Files []Entry }
	if json.NewDecoder(call("GET", "list", 200).Body).Decode(&list) != nil || len(list.Files) != 1 || list.Files[0].ID == file {
		t.Fatal("listing")
	}
	p := "file?id=" + list.Files[0].ID
	r := call("GET", p, 206, func(r *http.Request) { r.Header.Set("Range", "bytes=1-3") })
	kind, params, err := mime.ParseMediaType(r.Header.Get("Content-Disposition"))
	if r.Header.Get("Content-Range") != "bytes 1-3/6" || err != nil || kind != "attachment" || params["filename"] != "演示.mp4" {
		t.Fatal(r.Header)
	}
	if call("HEAD", p, 200).Header.Get("Content-Disposition") != r.Header.Get("Content-Disposition") {
		t.Fatal("download filename differs for HEAD")
	}
	if call("GET", p+"&preview=1", 200).Header.Get("Content-Type") != "video/mp4" {
		t.Fatal("preview")
	}
	old := s.base
	s = newSession(Config{Upload: true, Password: "abc"})
	call("GET", "list", 404, func(r *http.Request) { r.URL.Path = old + "list" })
	call("GET", "list", 401)
	call("POST", "upload?name=test", 401)
	cookie = call("POST", "login", 204).Cookies()[0]
	call("GET", "list", 200)
	call("POST", "upload?name=test", 403, func(r *http.Request) { r.Header.Del("Origin") })
	for _, name := range []string{"../x", "a%5Cb", "x:y", ".hidden", ""} {
		call("POST", "upload?name="+name, 400)
	}
	call("POST", "upload?name=test", 201)
	call("POST", "upload?name=test", 409)
	call("POST", "upload?name=partial", 500, func(r *http.Request) { r.ContentLength = 7 })
	if _, e := os.Stat(file + "partial"); !os.IsNotExist(e) {
		t.Fatal("partial upload")
	}
	if data, e := os.ReadFile(file + "test"); string(data) != "abc" || e != nil {
		t.Fatal(e)
	}
	if s.Status().Online != 1 || len(s.Status().Transfers) != 2 {
		t.Fatal(s.Status())
	}
}
