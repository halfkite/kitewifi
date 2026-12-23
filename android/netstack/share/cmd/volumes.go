package main

import (
	"kitewifi/netstack/share"
	"os"
	"path/filepath"
	"strings"
)

type volume struct {
	Letter, Name   string
	Capacity, Free uint64
}

var enumerate = func() []volume { return nil }
var hidden = func(st os.FileInfo) bool { return false }

type computer struct {
	roots    map[string]disk
	volumes  []share.Entry
	excluded []string
	receiver *os.Root
}

func (v *computer) Close() {
	for _, d := range v.roots {
		d.Close()
	}
	if v.receiver != nil {
		v.receiver.Close()
	}
}
func protected(name string) bool {
	name = strings.ToLower(name)
	if strings.HasPrefix(name, ".") || strings.HasPrefix(name, "$") || strings.EqualFold(name, inbox) {
		return true
	}
	switch name {
	case "windows", "windows.old", "programdata", "program files", "program files (x86)", "appdata", "recovery", "system volume information", "documents and settings", "boot", "efi", "ntuser.dat", "credentials", "id_rsa", "id_ed25519", "ssh", "cookies", "login data", "secrets", "wallet.dat", "desktop.ini", "config.sys":
		return true
	}
	switch filepath.Ext(name) {
	case ".key", ".pem", ".pfx", ".p12", ".jks", ".kdbx", ".keystore", ".ppk":
		return true
	}
	return false
}
func (v *computer) blocked(p string) bool {
	p = strings.ToLower(filepath.Clean(p))
	for _, x := range v.excluded {
		if p == x || strings.HasPrefix(p, x+string(filepath.Separator)) {
			return true
		}
	}
	return false
}

// IDs are resolved exclusively from the session's directory listings.
func (v *computer) resolve(id string) (disk, string, error) {
	letter, rel, _ := strings.Cut(id, "/")
	d, ok := v.roots[letter]
	if !ok {
		return disk{}, "", os.ErrPermission
	}
	if rel == "" {
		return d, "", nil
	}
	if !filepath.IsLocal(rel) || filepath.Clean(rel) != rel || v.blocked(filepath.Join(d.Name(), rel)) {
		return disk{}, "", os.ErrPermission
	}
	p := ""
	for _, part := range strings.Split(rel, string(filepath.Separator)) {
		if protected(part) {
			return disk{}, "", os.ErrPermission
		}
		p = filepath.Join(p, part)
		st, e := d.Lstat(p)
		if e != nil || hidden(st) || st.Mode()&os.ModeSymlink != 0 {
			return disk{}, "", os.ErrPermission
		}
	}
	return d, rel, nil
}
func (v *computer) List(id string) ([]share.Entry, error) {
	if id == "" {
		return append([]share.Entry{}, v.volumes...), nil
	}
	d, rel, e := v.resolve(id)
	if e != nil {
		return nil, e
	}
	rows, e := d.List(rel)
	if e != nil {
		return nil, e
	}
	result := rows[:0]
	for _, f := range rows {
		if protected(f.Name) || v.blocked(filepath.Join(d.Name(), f.ID)) {
			continue
		}
		f.ID = id[:1] + "/" + f.ID
		result = append(result, f)
	}
	return result, nil
}
func (v *computer) Open(id string) (*os.File, error) {
	d, rel, e := v.resolve(id)
	if e != nil {
		return nil, e
	}
	return d.Open(rel)
}
func (v *computer) Create(name string) (*os.File, func(bool) error, error) {
	if v.receiver == nil {
		return nil, nil, os.ErrPermission
	}
	return (disk{v.receiver}).Create(name)
}
func mount(c command, drives []volume) (*computer, error) {
	v := &computer{roots: map[string]disk{}}
	for _, x := range strings.Split(c.Exclude, "|") {
		if x == "" {
			continue
		}
		if !filepath.IsAbs(x) {
			return nil, os.ErrInvalid
		}
		v.excluded = append(v.excluded, strings.ToLower(filepath.Clean(x)))
	}
	for _, drive := range drives {
		if c.Mode != "all" && !strings.Contains(c.Drives, drive.Letter) {
			continue
		}
		base := drive.Letter + ":\\"
		if v.blocked(base) {
			continue
		}
		root, e := os.OpenRoot(base)
		if e != nil {
			continue
		}
		v.roots[drive.Letter] = disk{root}
		v.volumes = append(v.volumes, share.Entry{ID: drive.Letter, Name: drive.Name + " (" + drive.Letter + ":)", Dir: true, Capacity: drive.Capacity, Free: drive.Free})
	}
	if len(v.roots) == 0 {
		return nil, os.ErrPermission
	}
	if c.Upload {
		home, e := os.UserHomeDir()
		if e != nil {
			v.Close()
			return nil, e
		}
		v.receiver, e = os.OpenRoot(home)
		if e != nil {
			v.Close()
			return nil, e
		}
	}
	return v, nil
}
