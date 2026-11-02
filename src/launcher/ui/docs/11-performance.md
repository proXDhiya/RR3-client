# Performance

While the game runs, **Performance** updates twice a second. To look at an earlier session, pick it in
the list at the top.

## The tiles

| Tile | Meaning |
|---|---|
| **Frame rate** | Frames per second right now. *avg* is the average since the start. *1% low* is how fast the slowest frames were. |
| **Frame time** | Milliseconds per frame. Lower is better. *p95* and *p99* are the 95th and 99th percentile. |
| **CPU (game)** | CPU used by the game, where 100 % is one core. *System* is the whole PC. |
| **Memory** | The game's memory. *Game heap* is the memory the game itself allocated. |
| **GPU load** and **GPU memory** | How busy your graphics card is, its memory, temperature, clock and power |
| **Draw calls / frame** | How many drawing commands the game sends per frame |
| **Log** | Errors and warnings written so far |

## Charts

**Where the frame time goes** splits each frame into the game's own work, presenting the frame,
Android side work, and waiting for the frame rate cap.

The **Threads** list shows which parts of the game use the CPU.

## Export

**Export CSV** saves the per second measurements of a session for a spreadsheet: frame rate, frame
times, CPU, memory, GPU, draw calls and errors.
