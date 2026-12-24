# Edge store

The three TODOs in `src/fl_edge_store.h` and `src/fl_edge_store.cc`. None changes
results, so each has to make the code simpler or faster to be worth it.

- [ ] `fl_edge_store.cc:227`, "Do we ever need more than two?": no. Only path ids 0
      and 1 are used, also in tests. Make `m_store` an array of two, and remove the
      resize and the assert.
- [ ] `fl_edge_store.cc:302`, level 1 has to be mutable: only for `mInterval`, which
      is set when a quad is flattened. Keep the intervals in a vector next to
      `m_lvl1`. The store itself stays mutable, as flattening also adds pixels, level
      2 segments and time ranges.
- [ ] `fl_edge_store.h:75`, nested vectors: every piece of a curve has a vector of
      sub-ranges. Measure how much time the allocations take first, see
      [benchmarks](../archive/benchmarks/README.md). Remove the TODO if it is little.
