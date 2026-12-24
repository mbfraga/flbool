# Interesting cases


Shapes sharing exact segments generally get stitched without difficulty,
but slight modifications (like rotation) can lead to segments that are
very hard to stitch together.

```
union
    circle(5,5,2),
    rotate
        circle(5,5,2)
        30
```


