# Release notes - emu68-vchiq-driver 0.9

Changes since 0.8.

- **Ready for Ctrl-Amiga-Amiga on a USB keyboard**, with a keyboard class that runs every
  reset handler (Neptune 6.6). That reset restarts only the 68k, as C:Reboot does, and
  `vchiq.device` now closes the link to the VideoCore before it, so the next boot resumes
  the link instead of repairing one left mid-flight.
- **Ready for the next Emu68's device tree.** `vchiq.device` and `VCHIQInfo` find the
  VideoCore's link, the memory it reaches and the RTG card's memory in the form that a
  later Emu68 will use, and in today's. Nothing changes on the Emu68 you have.
- **For developers: a bulk buffer outside the Pi's RAM is refused** with
  `IOERR_BADADDRESS`, Chip RAM for one. On a Pi 4 and CM4 the VideoCore used to read or
  write some other memory instead.
- **For developers:** `vi_ReachStart` is where the RAM starts now, no longer 0, and
  `vi_ReachBus` goes with it; the sum that gives a bus address is the same. Needs
  emu68-common 3.0.
- **For developers:** the doorbell's interrupt goes through `interrupt.library` on an Emu68
  that carries it, and through `gic400.library` on every other, as before. Building needs
  the headers of emu68-interrupt-library.

---

# Release notes - emu68-vchiq-driver 0.8

Changes since 0.4.

- **The video libraries moved to Kinora.** `videocodec.library`, `videocore.codec`,
  `vcjpeg.datatype`, `VCGrab` and `VCInfo` have a repository of their own
  ([videocodec-library](https://github.com/rondoval/videocodec-library)), whose notes list
  their changes since 0.4, and ship with [Kinora](https://github.com/rondoval/kinora). This
  component keeps `vchiq.device`, the link to the VideoCore, and `videocore.audio`. Nothing
  installed before is removed.
- **`VCHIQInfo` checks the link:** Emu68, the memory shared with the VideoCore,
  `vchiq.device`, the firmware, the Pi's temperature, power and clocks, and `gpu_mem`. It is
  the old `VCInfo` without its video half, which is now Kinora's.
- **Ctrl-Amiga-Amiga no longer waits** up to 1.6 s for the link to close: the whole Pi
  restarts anyway.
- **Removing `vchiq.device` from memory no longer crashes** when a program opens it or the
  Amiga reboots at the same moment.
- **For developers:** the test suite runs on emu68-common's `emu68test` harness
  (`tests/run.sh`), and the rig is `VCHIQTest`, with the device and sound commands. The
  repository is `emu68-vchiq-driver` now (it was `emu68-vchiq-library`); the versions below
  shipped under the old name.

---

# Release notes - emu68-vchiq-library 0.4

- **Camera pictures on the VideoCore.** The converter now takes a USB
  camera's uncompressed YUY2 and NV12 pictures, so Neptune's USBVideo can show
  a live picture of those modes too. `VCInfo CODECS` lists what the converter
  reads.
- **For programmers:** `VCCodecInfo.InputFormats` names the pixel formats an
  encoder or the converter reads, and others are refused at the open.
  `Formats` is now `OutputFormats`, what a decoder or converter writes.
- **VCGrab** records as before. Its Matroska writer now lives in a project of
  its own, [mkv-writer](https://github.com/rondoval/mkv-writer), which
  Neptune's USBVideo uses too.

---

# Release notes - emu68-vchiq-library 0.3

First public release. Video, JPEG pictures and sound run on the Raspberry
Pi's VideoCore chip, for AmigaOS on a PiStorm with a Pi 4 or CM4, and the 68k
stays almost idle.

**Experimental.** The stack's Install script offers its three parts
(`videocodec`, `videocore.audio`, `vcjpeg.datatype`) unticked. The
[README](README.md) has the setup.

---

## What's in it

- **Hardware video.** The VideoCore decodes H.264 and MJPEG and scales each
  picture to the screen.
- **Faster JPEG pictures in every program.** `vcjpeg.datatype` decodes
  baseline JPEGs of about 2 megapixels and more for MultiView, Workbench and
  anything else that loads pictures through datatypes: twice as fast as
  software at 5 megapixels, three times at 24. Other JPEGs stay with your
  JPEG datatype.
- **Sound through the Pi.** `videocore.audio`, an AHI driver, plays every AHI
  program to HDMI0, HDMI1 or the headphone jack, in stereo or 7.1.
- **Screen recording.** `VCGrab` records an RTG screen to an MKV file, and
  grabs stills, while the VideoCore does the work: 1080p at 30 fps takes about
  5% of the 68k. It is a commodity in `SYS:Tools/Commodities`, with an icon, a
  settings window and hot keys, and works from the shell too.
- **`VCInfo`** checks the setup part by part and says what to fix.
- **`videocodec.library`** gives programs all of this and more: decoding
  JPEG, PNG, GIF, BMP, TGA and PPM pictures, encoding H.264 and JPEG, scaling
  and converting pictures.

---

## Known limitations

- **Needs an Emu68 newer than 1.1.0-beta.1**, with `dtoverlay=cma` in
  `config.txt`: the tagged releases do not have that overlay yet.
- **H.264 is 8-bit, up to 1920x1080** or 1080x1920 upright. Larger or 10-bit
  video plays in software, slowly.
- **Full screen at 1080p needs 32 MiB of RTG memory**
  (`dtoverlay=videocore,mem=32`); with less it plays at about 17 fps.
- **The default `gpu_mem` plays one ordinary 1080p video or records a 1080p
  screen.** Two videos at once, a video during a recording, JPEGs over about 24
  megapixels through `vcjpeg.datatype` and videos with more than about 10
  reference frames need `gpu_mem=128`.
- **If the VideoCore stops answering, press Ctrl-Amiga-Amiga.** That restarts
  the Pi and the VideoCore with it; `C:Reboot` restarts only the 68k. A crash
  during a video or a recording can cause this. If the connection still does
  not come back, power off and on.
- **Not tried yet:** the Pi 3, and the headphone jack and the 7.1 channel
  order by ear.
- `vcjpeg.datatype` needs AmigaOS 3.2.
- `VCGrab` has no sound and no mouse pointer, and ends on screens that flip
  between bitmaps, as many games do.

---

## For developers

The archive's `Developer/` drawer has the headers, a minimal video player and
picture viewer with their sources, and the test tools. The API, the codec
driver interface and the build are in
[developer-guide.md](developer-guide.md), in the source repository.
