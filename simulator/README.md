# Simulator

Webots world for EdgePilot RT.

- `worlds/qnx_project.wbt`: a 3 m x 3 m arena with wooden boxes and an e-puck
  differential-drive robot.
- The robot is driven by the QNX controller through the Webots bridge
  (`host/webots_bridge`), which runs as an **extern** controller: set the e-puck's
  `controller` field to `<extern>`, press Play, then start the bridge with
  `webots-controller` (see `docs/running-the-demo.md`).
- `controllers/epuck_drive/`: the Phase 2 stand-alone controller (forward/turn
  pattern with odometry), kept as a simulation-only test.

Open on the Mac: Webots → File → Open World → `simulator/worlds/qnx_project.wbt`.
