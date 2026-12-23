# Touch controls

![Edit page](edit.png)

| Touch target | Action |
| --- | --- |
| Third key along the bottom | Cycle Radar, RTA and Scope |
| Pause on Radar | Freeze the display locally. The Mac keeps measuring. |
| RESET | Clear local history and send R to restart the Mac session. Requires Pi TX to adapter RX. |
| RTA chart and AUTO | Pick a band or adjust the scale to the current signal |
| Scope plot and 1 : 1 | Cycle gain or return to unity |
| Input label | Toggle draw rate, receive rate and CRC counters |
| Stereo | Save the frame to /var/lib/audiometer/screen.bmp |
| Level columns | Toggle extended meter height |
| Center measurements | Pick descriptors for six layout slots |
| LIB | Select a folder and recall or store a preset. The first five slots are read-only examples. |
| SYS | Adjust the software brightness, contrast, pixel aspect and font width |
| EDIT | Choose a row, change it with the minus and plus keys, then exit to save |

The display uses a 1024 × 600 framebuffer. The default pixel aspect correction is 0.9509. For a square-pixel screen, start near 1.000. On a physical panel, measure the radar horizontally and vertically. Multiply the current correction by the measured height divided by the measured width. Adjust font width separately after calibrating the circle.

For a rotated USB touch sensor, set TOUCH_ROTATION to 90, 180 or 270 in /etc/default/audiometer-display and restart audiometer-display.service. The setting only changes the touch mapping. Local presets and calibration live under /var/lib/audiometer.
