package main

import (
	"golang.org/x/sys/windows"
	"os"
	"syscall"
)

func init() {
	enumerate = func() []volume {
		var out []volume
		mask, e := windows.GetLogicalDrives()
		if e != nil {
			return nil
		}
		for i := 0; i < 26; i++ {
			if mask&(1<<i) == 0 {
				continue
			}
			letter := string(rune('A' + i))
			root, _ := windows.UTF16PtrFromString(letter + ":\\")
			kind := windows.GetDriveType(root)
			if kind != windows.DRIVE_FIXED && kind != windows.DRIVE_REMOVABLE {
				continue
			}
			v := volume{Letter: letter}
			if windows.GetDiskFreeSpaceEx(root, &v.Free, &v.Capacity, nil) != nil {
				continue
			}
			var name [260]uint16
			if windows.GetVolumeInformation(root, &name[0], uint32(len(name)), nil, nil, nil, nil, 0) == nil {
				v.Name = windows.UTF16ToString(name[:])
			}
			if v.Name == "" {
				v.Name = "本地磁盘"
			}
			out = append(out, v)
		}
		return out
	}
	hidden = func(st os.FileInfo) bool {
		info, ok := st.Sys().(*syscall.Win32FileAttributeData)
		return !ok || info.FileAttributes&(windows.FILE_ATTRIBUTE_HIDDEN|windows.FILE_ATTRIBUTE_SYSTEM|windows.FILE_ATTRIBUTE_REPARSE_POINT) != 0
	}
}
