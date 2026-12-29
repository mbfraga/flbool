# Vectorization

Whether SIMD would make anything faster, by hand or by the compiler.

**Not planned**, and kept for context. See [why](#why-it-is-not-planned). One place was
prototyped at `e43e5eb`, and is not merged. The rest is judged from the code and from older
measurements, not tried.

## Why it is not planned

- **The gain is narrow.** Only the scan of active chains gains from it, and only with many
  of them: 9 to 14% with 1000 to 4000. The average of all benchmarks is -0.8%, about the same
  as noise.
- **It needs intrinsics.** A loop for the compiler to vectorize was slower with
  `active/4000`. ARM and WebAssembly would each need their own version, or keep the plain
  loop.
- **Small shapes do not gain**, and some seem to be 1 to 4% slower.
- **The scan stays quadratic.** With thousands of active chains, a better data structure
  should help more, see [instead](#instead).

Reconsider it if inputs with hundreds of active chains turn out to be common.

## Prototype: the scan of active chains

`Intersector::run` compares the vertical bounds of every new chain with those of all active
ones. Most are not close, so it is a long loop of comparisons that rarely does anything.

- `ActiveChain` was divided into three vectors: top, bottom and key.
- 8 chains are compared at a time with SSE2, and the hits are visited in the same order as
  before. SSE2 is part of every x86-64, so no compiler flag or check at runtime is needed.
- What is left at the end is compared one by one.

```cpp
const __m128d top = _mm_set1_pd(added.top);
const __m128d bottom = _mm_set1_pd(added.bottom);
auto compareTwo = [&](size_t k) {
  return _mm_castpd_si128(
      _mm_and_pd(_mm_cmplt_pd(top, _mm_loadu_pd(&bottoms[k])),
                 _mm_cmplt_pd(_mm_loadu_pd(&tops[k]), bottom)));
};
for (; i + 8 <= keys.size(); i += 8) {
  const __m128i a = _mm_packs_epi32(compareTwo(i), compareTwo(i + 2));
  const __m128i b = _mm_packs_epi32(compareTwo(i + 4), compareTwo(i + 6));
  // Two bits per chain, of which one is enough
  unsigned hits = unsigned(_mm_movemask_epi8(_mm_packs_epi16(a, b))) & 0x5555;
  for (; hits; hits &= hits - 1) {
    find_crossings(added.key, keys[i + size_t(std::countr_zero(hits)) / 2]);
  }
}
```

### Results

Ryzen 9950X3D, GCC 16, `-O3`, asserts on. Change of the total in cycles. Three runs of
each build, taking turns, compared with the best run without the change:

| Case | Unchanged | SSE2 |
|------|----------:|-----:|
| `active/4000`               | 0 to +2.5% | -13.4 to -14.3% |
| `active/1000`               | 0 to +2.2% | -8.9 to -9.5% |
| `small_in_large/2500`       | 0 to +0.6% | -2.0 to -2.5% |
| `small_in_large/100`        | 0 to +0.7% | -0.1 to +0.3% |
| `base/polygon/many/overlap` | 0 to +0.7% | -1.9 to -3.1% |
| `base/polygon/many/apart`   | 0 to +0.6% | -0.9 to -1.5% |
| `base/cubics/many/overlap`  | 0 to +0.9% | -0.7 to -0.9% |
| `circles/equal`             | 0 to +0.4% | -0.5 to +1.7% |
| `circles/equal_reversed`    | 0 to +0.8% | -0.3 to +3.2% |
| `shared/part`               | 0 to +0.2% | +1.8 to +2.0% |
| `shared/part_reversed`      | 0 to +2.1% | +1.2 to +3.6% |

- All other cases were only run once, and were between -1.5 and +1.5%.
- Finding intersections itself took 46 to 50% less with `active/*`, in a single run.
- All results have the same bits as before, and the unit tests and conformance cases pass.
- The small cases may be slower because three vectors are allocated instead of one. That is
  an assumption.

### Without intrinsics

The same three vectors, with a loop over blocks of 16 that only finds out if there is any
hit, so that the compiler can vectorize it. Results have the same bits. In a single run,
`active/1000` took 3.7% less, but `active/4000` 6.6% more, and the average was +0.5%.

## Not tried

- **Flattening.** Curves are halved on demand, one point at a time, see
  [small curves](../small-curves/README.md). There is no batch of points to vectorize.
- **Pixel lookups.** Most visit about two pixels, see
  [performance](../performance/README.md#4-pixel-lookups).
- **The sweep.** It is 46% of `active/4000`, but much of that is probably searching and
  shifting sorted arrays. Shifting is a `memmove`, which the C library vectorizes already.
- **Bounds and Bézier math**, with x and y in one register. The gain is probably small, and
  fused multiply-adds could change the last bits of results.
- **Sorting, stitching and graphs.** Mostly branches and following indices.

Compiler flags do not help either: `-march=native` saved 4%, and can not be used for a
library that others distribute. SIMD made no difference for
[WebAssembly](../small-curves/README.md#webassembly).

## Instead

For many active segments, these are likely better. Both were considered in
[performance](../performance/README.md), before curves were flattened on demand, so measure
again first:

- **Horizontal bands**, so that only chains in the same bands are compared. Together with the
  sums per block, which are done, that was 37% less with `active/4000`. The sums alone were
  17%, so bands would be about 24% (calculated, not measured). It is portable, but about 100
  lines more, and up to 4% slower with few active segments.
- **A sweep status in blocks**, so that an event does not shift all of it. It can change
  results in rare cases, as it is searched in another order.

Bands and SSE2 speed up the same scan, so their gains do not add up.
