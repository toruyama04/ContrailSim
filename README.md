# FluidSolver

## Controls

- `1`: select the default overview camera.
- `2`: follow the aircraft from behind (the aircraft itself is not rendered).
- Mouse wheel: zoom along the selected view direction.
- `Space`: start or pause the simulation (starts paused).
- `F`: toggle 10x simulation speed (normal speed is real-time).

The simulation panel shows parameters, elapsed time and active particles
(all states except unreleased and extinguished). This count is not yet a
physical contrail-survival calculation.

Extreme zoom can cause clipping or loss of visual precision; numerical safety
limits prevent the camera position from becoming invalid.

The simulation advances in fixed 1-second steps: at normal speed, 1 simulated
second takes 1 real second; 10x mode takes 0.1 real seconds per step. The
one-second timestep may still be too coarse to resolve subsecond contrail
phenomena, especially during their initial formation.
