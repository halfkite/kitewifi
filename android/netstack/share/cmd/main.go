// Windows helper. Its control channel consists exclusively of inherited pipes.
package main

import (
	"bufio"
	"encoding/json"
	"fmt"
	"io"
	"kitewifi/netstack/share"
	"net"
	"os"
	"path/filepath"
	"strings"
)

const inbox = "kitewifi 收件箱"

type disk struct{ *os.Root }

func (d disk) List(id string) ([]share.Entry, error) {
	if id == "" {
		id = "."
	}
	dir, e := d.Root.Open(id)
	if e != nil {
		return nil, e
	}
	defer dir.Close()
	items, e := dir.ReadDir(10001)
	if len(items) > 10000 {
		return nil, os.ErrInvalid
	}
	if len(items) == 0 && e != nil && e != io.EOF {
		return nil, e
	}
	rows := []share.Entry{}
	for _, it := range items {
		if strings.HasPrefix(it.Name(), ".") || strings.EqualFold(it.Name(), inbox) || it.Type()&os.ModeSymlink != 0 {
			continue
		}
		info, e := it.Info()
		if e != nil || hidden(info) || (!info.IsDir() && !info.Mode().IsRegular()) {
			continue
		}
		rows = append(rows, share.Entry{Name: it.Name(), Dir: it.IsDir(), Size: info.Size(), Modified: info.ModTime().UnixMilli(), ID: filepath.Join(id, it.Name())})
	}
	return rows, nil
}
func (d disk) Open(id string) (*os.File, error) {
	f, e := d.Root.Open(id)
	if e != nil {
		return nil, e
	}
	st, e := f.Stat()
	if e != nil || !st.Mode().IsRegular() {
		f.Close()
		return nil, os.ErrInvalid
	}
	return f, nil
}
func (d disk) Create(name string) (*os.File, func(bool) error, error) {
	if !filepath.IsLocal(name) {
		return nil, nil, os.ErrInvalid
	}
	if err := d.Mkdir(inbox, 0700); err != nil && !os.IsExist(err) {
		return nil, nil, err
	}
	st, e := d.Lstat(inbox)
	if e != nil || !st.IsDir() || st.Mode()&os.ModeSymlink != 0 {
		return nil, nil, os.ErrInvalid
	}
	sub, e := d.OpenRoot(inbox)
	if e != nil {
		return nil, nil, e
	}
	f, e := sub.OpenFile(name, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		sub.Close()
		return nil, nil, e
	}
	return f, func(ok bool) error {
		defer sub.Close()
		if !ok {
			return sub.Remove(name)
		}
		return nil
	}, nil
}
func addresses() []string {
	out := []string{}
	addrs, _ := net.InterfaceAddrs()
	for _, a := range addrs {
		if ip, ok := a.(*net.IPNet); ok && ip.IP.To4() != nil && ip.IP.IsPrivate() {
			out = append(out, a.String())
		}
	}
	return out
}

type command struct {
	share.Config
	Action, Folder        string
	Mode, Drives, Exclude string
	Custom                bool
}

// Only the local control channel can restore a previously picked folder.
// Do not serialize Config: it contains the access password.
type preferences struct {
	Mode, Drives, Exclude, Folder, Address                     string
	Generated, IncludePassword, Upload, Custom, ManualPassword bool
	DurationSeconds                                            int
}

const prefsPath = "share-settings.json"

func loadPreferences() *preferences {
	b, err := os.ReadFile(prefsPath)
	var p preferences
	if err != nil || json.Unmarshal(b, &p) != nil || p.Address == "" ||
		(p.Mode != "folder" && p.Mode != "all" && p.Mode != "drives") {
		return nil
	}
	return &p
}

func (p *preferences) save() error {
	b, err := json.Marshal(p)
	if err != nil {
		return err
	}
	tmp, err := os.CreateTemp(".", "share-settings-*.tmp")
	if err != nil {
		return err
	}
	defer os.Remove(tmp.Name())
	_, err = tmp.Write(b)
	closeErr := tmp.Close()
	if err != nil {
		return err
	}
	if closeErr != nil {
		return closeErr
	}
	return os.Rename(tmp.Name(), prefsPath)
}

func main() {
	in := bufio.NewScanner(os.Stdin)
	enc := json.NewEncoder(os.Stdout)
	enc.SetEscapeHTML(false)
	remember := len(os.Args) == 2 && os.Args[1] == "--remember"
	var last *preferences
	if remember {
		last = loadPreferences()
	}
	var server *share.Server
	var root *os.Root
	var pc *computer
	var drives []volume
	var mode string
	var excluded, letters string
	var folder string
	stop := func() {
		if server != nil {
			server.Stop()
			server = nil
		}
		if root != nil {
			root.Close()
			root = nil
		}
		folder = ""
		if pc != nil {
			pc.Close()
			pc = nil
		}
		mode = ""
		excluded, letters = "", ""
	}
	defer stop()
	for in.Scan() {
		var c command
		if json.Unmarshal(in.Bytes(), &c) != nil {
			return
		}
		addrs := addresses()
		if drives == nil || c.Action == "start" || c.Action == "status" {
			drives = enumerate()
		}
		result := map[string]any{"addresses": addrs, "ok": true, "drives": drives}
		if c.Action == "stop" || (server != nil && server.Expired()) {
			stop()
		}
		starting := c.Action == "start" && server == nil
		if starting {
			valid := c.Address == "127.0.0.1/32"
			for _, a := range addrs {
				if a == c.Address {
					valid = true
				}
			}
			if valid && (c.Mode == "all" || c.Mode == "drives") {
				if len([]rune(strings.TrimSpace(c.Password))) < 6 {
					result["error"] = "磁盘分享需设置至少 6 位临时密码"
				} else {
					var err error
					pc, err = mount(c, drives)
					if err == nil {
						server, err = share.Start(c.Config, pc)
					}
					if err != nil {
						stop()
						result["error"] = "无法共享，请检查磁盘、排除目录和网卡"
					} else {
						mode = c.Mode
						excluded = c.Exclude
						for _, v := range pc.volumes {
							letters += v.ID
						}
						folder = "此电脑"
					}
				}
			} else if !valid || !filepath.IsAbs(c.Folder) || strings.HasPrefix(c.Folder, "\\\\") {
				result["error"] = "请选择本地文件夹和有效的局域网地址"
			} else {
				var err error
				root, err = os.OpenRoot(c.Folder)
				if err == nil {
					server, err = share.Start(c.Config, disk{root})
				}
				if err != nil {
					stop()
					result["error"] = fmt.Sprint("无法开启分享，请检查目录权限和网络设置 · ", err)
				} else {
					folder = c.Folder
				}
			}
		}
		if server != nil && starting && remember {
			last = &preferences{Mode: c.Mode, Drives: c.Drives, Exclude: c.Exclude, Folder: c.Folder, Address: c.Address,
				Generated: c.Generated, IncludePassword: c.Generated && c.IncludePassword, Upload: c.Upload,
				DurationSeconds: c.DurationSeconds, Custom: c.Custom, ManualPassword: !c.Generated && c.Password != ""}
			if last.save() != nil {
				result["warning"] = "分享已开启，但无法保存设置"
			}
		}
		if last != nil {
			result["last"] = last
		}
		if server != nil {
			result["status"] = server.Status()
			result["folder"] = folder
			result["mode"] = mode
			result["excluded"], result["letters"] = excluded, letters
		}
		if enc.Encode(result) != nil {
			return
		}
	}
}
