# Optimization coverage for the story build

Compare behavior against [ModernCore at 16f810b](https://github.com/xKumorio/ModernCore/tree/16f810b83e203f3a2bbe924ad970578c505693e6/src).
The Windows build runs the native story code in one process. Its renderers
use Vulkan. A full port would need equivalent results under the same camera
motion, input, animation, lighting and streaming load. Counting functions
or averaging the items below cannot measure that.

| Area | Available in the story build | Limit of the evidence |
| --- | --- | --- |
| CPU lookup and math | Model and texture indices, duplicate and range handling, invalidation, vector and matrix operations | Does not cover every collision, animation, reference or line-of-sight optimization |
| Streaming | Adjacent reads, priority scan, distance filtering and sector spans | Native resource construction, dependency handling and eviction remain |
| Scene reuse | Road and world ranges, projected sector rows, live slot traversal | Reuse requires matching inputs. The world still visits live entities |
| Geometry | Direct rigid and skinned batches, compatible runtime programs, hosted indirect draws | Unsupported programs and graphics states take the original path |
| Depth rejection | Conservative depth tiles and per-mesh indirect arguments, common shaders with two layouts | Requires sufficient depth coverage. Reject counts alone do not measure performance |
| Replay | Compatible secondary commands in direct Vulkan, native replay in hosted Vulkan | Does not establish independent presentation or full replay of particles, effects, reflections, text or the HUD |
| Motion | Fixed gameplay steps and interpolated presentation in supported paths, including OpenLCS camera and moving poses | No shared equivalent of every sub-tick GPU motion and input path. Wheels, doors and rotors need separate checks |
| Lighting | Chapter materials and lighting retained | No claim of equivalent ambient occlusion, filtering or shadow caching. Depth rejection is a visibility optimization |
| Integration | A common post-physics plugin interface with separate profile roots | Executable-specific ASI hooks, multiplayer client patches and DirectX device interfaces are outside this build |

## Evidence to collect

1. Run [the build and GPU checks](README.md) with the same dependencies as
   the executable. Verify the SHA-256 of every staged copy.
2. Use an outdoor scene after player control. Inspect the objective and a
   moving vehicle. Compare the direct and hosted trace events separately.
   Confirm that the live observer saw gameplay, mission and vehicle ticks.
3. Disable one feature at a time for diagnosis. Inspect the same scene with
   moving characters, a camera cut and transparent foreground objects.
   Check the HUD and shadows as well as solid geometry.
4. Benchmark separately with tracing, readback and plugins outside the
   timing window. Record median FPS, throughput and p99 frame time. Match
   settings within each chapter. Different cities cannot rank renderers.
5. Check native mission outcomes and reloads separately. A valid script
   table, a running opening mission or a loaded save does not prove that
   the campaign can be finished.
