package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestComputer(t *testing.T) {
	dir := t.TempDir()
	for _, name := range []string{"Windows", "AppData", "private", "visible"} {
		if err := os.Mkdir(filepath.Join(dir, name), 0700); err != nil {
			t.Fatal(err)
		}
	}
	root, err := os.OpenRoot(dir)
	if err != nil {
		t.Fatal(err)
	}
	pc := computer{roots: map[string]disk{"X": {root}}, excluded: []string{strings.ToLower(filepath.Join(dir, "private"))}}
	defer pc.Close()
	rows, err := pc.List("X")
	if err != nil || len(rows) != 1 || rows[0].Name != "visible" {
		t.Fatal(rows, err)
	}
	for _, id := range []string{"X/private", "X/AppData", "X/Windows", "Y/visible", "X/../folder"} {
		if _, err := pc.List(id); err == nil {
			t.Fatal("accepted", id)
		}
	}
}
func TestStorage(t *testing.T) {
	parent := t.TempDir()
	dir := filepath.Join(parent, "share")
	if e := os.Mkdir(dir, 0700); e != nil {
		t.Fatal(e)
	}
	root, e := os.OpenRoot(dir)
	if e != nil {
		t.Fatal(e)
	}
	defer root.Close()
	d := disk{root}
	if e := os.WriteFile(filepath.Join(parent, "secret"), []byte("x"), 0600); e != nil {
		t.Fatal(e)
	}
	if _, e := d.Open("../secret"); e == nil {
		t.Fatal("outside root")
	}
	f, finish, e := d.Create("上传.txt")
	if e != nil {
		t.Fatal(e)
	}
	f.Close()
	finish(true)
	if _, _, e := d.Create("上传.txt"); e == nil {
		t.Fatal("overwrite")
	}
	if rows, e := d.List(""); e != nil || len(rows) != 0 {
		t.Fatal("inbox exposed", e)
	}
}
