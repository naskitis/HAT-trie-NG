module example

go 1.21

require hat_trie v0.0.0

// Copy bindings/go/ (hat_trie.go plus the staged .c/.h files) into your project, or point at it like this:
replace hat_trie => ../../bindings/go
