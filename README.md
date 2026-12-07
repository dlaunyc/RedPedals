# RedPedals
A programmable digital guitar effects pedal and a mobile companion app for creating, saving, sharing, and performing with custom tones.
Project overview

The goal is to give guitarists a flexible digital pedalboard that is easy to configure and practical to use while playing. A mobile app will provide detailed tone editing, while the physical pedal will process the guitar signal and recall saved presets independently.

The system has two intended modes:

- **Practice Mode:** Create a signal chain, adjust effect parameters, and hear changes as they are made.
- **Performance Mode:** Use presets stored on the pedal and switch between them through physical controls, without requiring a phone or internet connection.

The project combines analog electronics, embedded programming, digital signal processing (DSP), mobile interface design, and communication between hardware and software.

## Inspiration and design goals

The central idea is to bring the flexibility of an editable digital pedalboard into a dedicated piece of guitar hardware. A tone should be something a guitarist can experiment with, save, revisit during a performance, and share with another player.

The design draws on the familiar workflow of arranging individual pedals into a signal chain. The app extends that workflow with editable effect order, reusable presets, numerical controls, and performance arrangements. The physical pedal provides access to prepared sounds while the guitarist is playing.

Ease of use, practicality, and accessibility guide the project. Detailed editing belongs in an interface with enough space to show the controls clearly; performing requires dependable access to saved sounds. Core local functionality should work without an account, and playing should remain possible without internet access.

The main goals are to:

1. **Process guitar audio locally.** Run effects on the pedal and develop a usable audio path from guitar input to amplifier output.
2. **Make tone creation approachable.** Let users add effects from a library, change their order, and adjust controls while listening.
3. **Make sounds reusable.** Save individual effect setups and complete signal chains, then recall them from the pedal.
4. **Support preparation for live playing.** Organize presets into ordered performance arrangements with groups and notes.
5. **Enable sharing.** Include preset sharing by link in the planned first app version, with broader community features considered later.

## Current firmware: Seed 3 effects and presets

This firmware uses the installed DaisySP `overdrive`, `tremolo`, and `delayline` modules demonstrated in `DaisyExamples/seed/DSP`. It runs the incoming guitar audio through overdrive, then tremolo, then delay. Each stage can be switched independently. The prototype uses fixed effect settings and stores the combination of enabled effects in four onboard flash slots. It starts in clean bypass and restores a saved sound when you select a slot.

### Build and flash

1. Keep a copy of your working clean pass-through firmware for rollback.
2. Clone or download this repository and open its folder in a terminal. Run `make` to build. The default library path is `~/Code/DaisyExamples`. For a different installation, pass `DAISY_EXAMPLES=/path/to/DaisyExamples` to both Make commands.
3. Turn the amp volume down, put the Daisy into STM32 DFU mode by holding BOOT while pressing and releasing RESET, then release BOOT. Run `make program-dfu`. This replaces the program in internal flash. The bundled `Seed3Effects.bin` is the same build produced by Make.
4. After the board restarts, run `ls /dev/cu.usbmodem*` to find its USB serial port. Open it with `screen /dev/cu.usbmodemXXXX 115200`, using the actual path. Turn the amp up gradually. Press `?` to see the commands. Keys act immediately. To exit screen on macOS, press Ctrl+A, then backslash, then confirm with `y`.

| Key | Action |
| --- | --- |
| `0` | Turn off all effects |
| `1` | Toggle overdrive for a clipped, crunchy sound |
| `2` | Toggle tremolo for a five-pulse-per-second volume change |
| `3` | Toggle delay for 350 ms repeats |
| `A`–`D` | Save the current combination to the matching slot. Saving again replaces that slot. |
| `a`–`d` | Load the matching slot |
| `s` | Show the current combination |

### Bench check

Play through clean bypass, then toggle each effect by itself with `0` between effects. Next, press `0`, `1`, `3`, `A` to save overdrive plus delay. Press `0`, `2`, `B` to save tremolo alone. Press `a` and `b` to compare the sounds. Restart the board, reopen the serial port, then press `a` and `b` again to verify that both combinations survived restart.

Check the guitar audio at the same input and output used for the clean test. The firmware applies the same chain separately to left and right and uses the amp and guitar connections already in place.

The prototype reserves QSPI offsets `0x7F8000` through `0x7FFFFF` for its four slots. Keep that range free if you later add QSPI applications or sample storage. Playback continues after the USB serial session closes as long as the board stays powered.
