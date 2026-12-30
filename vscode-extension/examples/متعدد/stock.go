// Go: المخزون
package main

import "errors"

type Store struct{ Left map[string]int }

func (s *Store) Take(name string, qty int) (int, error) {
	if s.Left[name] < qty {
		return 0, errors.New("المخزون لا يكفي: " + name)
	}
	s.Left[name] -= qty
	return s.Left[name], nil
}

func NewStore(initial map[string]int) *Store { return &Store{Left: initial} }

var Exports = map[string]any{"store": NewStore, "echo": func(v any) any { return v }}
