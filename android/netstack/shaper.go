package main

import (
	"context"
	"encoding/json"
	"errors"
	"sync/atomic"
	"time"
)

type Rule struct {
	Up, Down float64
	Priority int
	Block    bool
}
type Policy struct {
	Up, Down float64
	Apps     map[int]Rule
}

func validSpeed(n float64) bool { return n == 0 || n >= 0.001 && n <= 100000 }
func parse(raw string) (Policy, error) {
	var p Policy
	if err := json.Unmarshal([]byte(raw), &p); err != nil {
		return p, err
	}
	if !validSpeed(p.Up) || !validSpeed(p.Down) || len(p.Apps) == 0 {
		return p, errors.New("invalid pool")
	}
	for uid, r := range p.Apps {
		if uid < 10000 || !validSpeed(r.Up) || !validSpeed(r.Down) || r.Priority < 1 || r.Priority > 5 {
			return p, errors.New("invalid rule")
		}
	}
	return p, nil
}

type bucket struct {
	rate, credit float64
	last         time.Time
}

func (b *bucket) available(n float64, now time.Time) bool {
	if b.rate == 0 {
		return true
	}
	b.credit = min(max(65535, b.rate*.05), b.credit+now.Sub(b.last).Seconds()*b.rate)
	b.last = now
	return b.credit >= n
}

type request struct {
	n    float64
	done chan struct{}
	ctx  context.Context
	q    *queue
}
type queue struct {
	bucket
	weight, served float64
	waiting        []request
}
type meter struct {
	buckets [2]queue
	bytes   [2]atomic.Uint64
	blocked bool
}
type scheduler struct {
	pool     bucket
	incoming chan request
	active   map[*queue]bool
	baseline float64
}

func newScheduler(limit float64) *scheduler {
	return &scheduler{pool: bucket{rate: limit * 125000, last: time.Now()}, incoming: make(chan request, 256), active: make(map[*queue]bool)}
}
func (s *scheduler) enqueue(r request) {
	q := r.q
	if !s.active[q] {
		q.served = max(q.served, s.baseline)
		s.active[q] = true
	}
	q.waiting = append(q.waiting, r)
}
func (s *scheduler) dispatch(now time.Time) bool {
	var pick *queue
	for q := range s.active {
		for len(q.waiting) > 0 && q.waiting[0].ctx.Err() != nil {
			q.waiting = q.waiting[1:]
		}
		if len(q.waiting) == 0 {
			delete(s.active, q)
			continue
		}
		if q.available(q.waiting[0].n, now) && (pick == nil || q.served < pick.served) {
			pick = q
		}
	}
	if pick == nil {
		return false
	}
	r := pick.waiting[0]
	if !s.pool.available(r.n, now) {
		return false
	}
	s.baseline = max(s.baseline, pick.served)
	pick.served = s.baseline + r.n/pick.weight
	pick.credit -= r.n
	s.pool.credit -= r.n
	pick.waiting = pick.waiting[1:]
	if len(pick.waiting) == 0 {
		delete(s.active, pick)
	}
	close(r.done)
	return true
}
func (s *scheduler) run(ctx context.Context) {
	for {
		var tick <-chan time.Time
		if len(s.active) > 0 {
			tick = time.After(2 * time.Millisecond)
		}
		select {
		case <-ctx.Done():
			return
		case r := <-s.incoming:
			s.enqueue(r)
		case <-tick:
		}
		now := time.Now()
		for s.dispatch(now) {
		}
	}
}
func (s *scheduler) wait(ctx context.Context, q *queue, n int) bool {
	if s.pool.rate == 0 && q.rate == 0 {
		return ctx.Err() == nil
	}
	r := request{float64(n), make(chan struct{}), ctx, q}
	select {
	case <-ctx.Done():
		return false
	case s.incoming <- r:
	}
	select {
	case <-ctx.Done():
		return false
	case <-r.done:
		return true
	}
}
