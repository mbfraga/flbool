# Release

What to do before the first release, in no particular order.

- [x] Finish step 1 of [error handling](../error-handling/README.md), as it changes
      the API.
- [x] Settle the [tolerance defaults](../archive/tolerance-defaults/README.md), as changing
      them later changes results.
- [ ] Turn `FL_ENABLE_RUNTIME_ASSERTS` off by default. Already decided in
      [the file review](../archive/file-review.md): until then, a failed assert stops
      the program using the library. Without them internal failures are silent, so
      step 2 of error handling should come first.
- [ ] Reformat with `.clang-format`, in a commit of its own and when nobody else is
      working on the code. 50 of 53 files did not match at the time of the review.
- [ ] Write the "Background" in `include/flbool/fl_boolean_op.h`, which only says
      TODO. Move the personal notes there to a document, and keep what a user of
      the function needs.
