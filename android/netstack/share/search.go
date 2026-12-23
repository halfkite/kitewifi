package share

import (
	"encoding/json"
	"net/http"
	"strings"
)

// Search only issues visitor IDs for matches and their parents. Scanning a
// large disk must not fill the session's handle table with unrelated files.
func (s *Server) expose(f Entry) (Entry, bool) {
	s.mu.Lock()
	defer s.mu.Unlock()
	k := s.keys[f.ID]
	if k == "" {
		if len(s.keys) >= 100000 {
			return Entry{}, false
		}
		k = token()
		s.keys[f.ID] = k
	}
	s.entries[k] = f
	f.ID = k
	return f, true
}
func (s *Server) search(w http.ResponseWriter, r *http.Request, start Entry) {
	q := strings.ToLower(strings.TrimSpace(r.URL.Query().Get("q")))
	if q == "" || len(q) > 256 {
		http.Error(w, "query", 400)
		return
	}
	select {
	case s.searches <- struct{}{}:
		defer func() { <-s.searches }()
	default:
		http.Error(w, "busy", 429)
		return
	}
	h := w.Header()
	h.Set("Content-Type", "application/x-ndjson")
	enc := json.NewEncoder(w)
	count, dirs, skipped := 0, 0, 0
	visited := map[string]bool{}
	var walk func(string, []Entry) bool
	walk = func(id string, parents []Entry) bool {
		if r.Context().Err() != nil || len(parents) > 100 || dirs >= 50000 {
			return false
		}
		if visited[id] {
			return true
		}
		visited[id] = true
		dirs++
		items, err := s.files.List(id)
		if err != nil {
			skipped++
			return true
		}
		if dirs%50 == 1 {
			if enc.Encode(map[string]int{"scanned": dirs}) != nil {
				return false
			}
			if fl, ok := w.(http.Flusher); ok {
				fl.Flush()
			}
		}
		for _, item := range items {
			if !strings.Contains(strings.ToLower(item.Name), q) {
				continue
			}
			chain := make([]Entry, 0, len(parents)+1)
			for _, v := range append(parents, item) {
				f, ok := s.expose(v)
				if !ok {
					return false
				}
				chain = append(chain, f)
			}
			if enc.Encode(map[string]any{"chain": chain}) != nil {
				return false
			}
			count++
			if count >= 2000 {
				return false
			}
		}
		for _, item := range items {
			if item.Dir && !walk(item.ID, append(parents, item)) {
				return false
			}
		}
		return true
	}
	complete := walk(start.ID, nil)
	enc.Encode(map[string]any{"done": true, "limited": !complete, "scanned": dirs, "skipped": skipped})
}
