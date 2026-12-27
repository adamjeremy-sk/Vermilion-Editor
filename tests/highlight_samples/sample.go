// Package main is a sample.
package main

import "fmt"

type Point struct { X, Y int `json:"x"` }

func (p *Point) Move(by ...float64) (err error) {
	defer func() { recover() }()
	for i := range by { go fmt.Printf("%d\n", i) }
	var r rune = '\n'
	raw := `raw \n string
over lines`
	return nil
}
