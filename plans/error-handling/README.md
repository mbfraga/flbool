# Error handling

## Now

- `boolean_op` returns -1 for a null result, an invalid tolerance and an invalid
  coordinate. The caller can not tell which.
- Internal failures are only caught by `FL_ASSERT`. With asserts on, that stops the
  program using the library. With asserts off, the code carries on: for example,
  `src/fl_boolean_op.cc:237` skips an edge if its left event is missing, and
  `boolean_op` still returns 0.

## Steps

### 1. Say what is wrong with the input

- [ ] Return an enum: ok, no result, invalid tolerance, invalid coordinate.
- [ ] Update the README and the conformance subject. This changes the API, so do it
      before a release.

### 2. Report internal failures

- [ ] List the `FL_ASSERT(false)` in `src/`, and sort them into those that can be
      ignored safely and those that make the result wrong.
- [ ] Pass the second kind up to `boolean_op`, as an internal error.
- [ ] Write nothing to the sink in that case, as for invalid input.
- [ ] Test it with asserts off. This needs a way to trigger a failure.

## To decide

- Whether a caller would rather have a slightly wrong result than none.
- Exceptions or not. An enum also works for the C API that the header mentions.
