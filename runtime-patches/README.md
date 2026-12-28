# runtime-patches

This game's own changes to the submodules, applied on top of N64Recomp-browser's patches, in order of name, by
`apply.cmake` here when `CMakeLists.txt` configures and when `tools/build_n64recomp.sh` runs. A new change is a new file per submodule, `<submodule>-<n>-<what>.patch`, numbered after
that submodule's highest, with a line here.

```
rt64-0001    F3DFLX2, the game's own microcode: drawn as F3DEX2 (RT64's database knows it but types it Unknown, so
             its lists ran as RDP commands), with its alpha light (MOVEMEM light 1) and its texture gen, which sets
             each vertex's alpha from the table G_DMA_IO points at by the normal's angle to that light and leaves its
             texture coordinates alone; the machines' paint and shading come from it. Frame matching pairs look ats
             only for vertices that have one.
rt64-0002    What the CPU writes into the framebuffer with no display list is shown (the Expansion Kit's messages about
             its disk, docs/architecture.md): RT64 presents early here, as each list ends, and did nothing at a VI. A
             VI now compares the shown framebuffer's RAM with what the last list left there, as RT64's other modes do,
             and presents it only if the CPU has changed it. That present is drawn once, with no frames between, and
             its writes are drawn even where a newer present takes its place. Where the CPU has filled the screen (three
             quarters of its pixels one value) the whole target is cleared and drawn again, so nothing of the last
             picture stays, at a wide window's sides or in the finer pixels of one that was the fill's colour already.
```
