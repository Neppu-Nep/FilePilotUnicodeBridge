# How the Unicode bridge works

The bridge helps File Pilot draw Unicode filenames and keeps the caret and selection aligned with the text.

## How the bridge gets loaded

File Pilot imports `DwmSetWindowAttribute` from `dwmapi.dll`. In this setup, Windows loads the bridge DLL beside `FPilot.exe`. That runs the bridge’s startup code inside File Pilot. The bridge forwards `DwmSetWindowAttribute` to the system DLL. [Windows DLL search order](https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-search-order) · [Startup code](src/dllmain.cpp)

## What the bridge hooks

File Pilot’s text functions are internal to the app. To hook a function, the bridge replaces its first few instructions in memory with a jump to bridge code. It saves those instructions and a jump back so it can still run the original function. [Hook setup](src/hooks.cpp)

### How the compatibility check works

Windows can load the DLL even if a File Pilot update changes its internal text code. The bridge checks that code before installing any hooks. [Layout profiles](src/patterns/compatibility_profiles.h)

Take `measure`, the function that tells File Pilot how much room a filename needs. The bridge checks it in three steps.

1. **Find the function.** Look for a short sequence of instructions. The sequence must appear exactly once.
2. **Check the instructions.** Copy the expected span of instructions and zero out address fields that can change when code moves. Compare the copy’s checksum, a fingerprint of those bytes, with the expected value.
3. **Check what it calls.** Make sure it calls the routines the bridge found for decoding UTF-8 and looking up the shapes used to draw characters.

The bridge also checks how the editor looks up keyboard commands and where it keeps the shared information used for mouse input and drawing. Both the drawing and editing checks must pass before the bridge installs its hooks. If no layout passes, the bridge still forwards the Windows call and File Pilot handles text as usual. If installing a hook fails partway through, the bridge tries to restore the original instructions. [Compatibility checks](src/compatibility.cpp) · [Hook setup](src/hooks.cpp)

## Drawing a filename

File Pilot normally looks up each character in its own font and draws its shape from a texture, an image the renderer can put on screen. Ordinary ASCII text and File Pilot’s icons usually keep using that path.

For a name like `你好.txt`, the bridge gives DirectWrite the whole filename. DirectWrite chooses the shapes, positions them, and can use another installed font for characters the preferred font lacks. The bridge uses that same layout to measure the name and draw it, so the space File Pilot reserves matches what appears.

The bridge turns the laid-out name into a small monochrome image so it can use File Pilot’s existing image-drawing code. The pixels tell File Pilot where to apply the text color and where to let the background show through. The bridge caches both the layout and the image so it can reuse them. [Text drawing](src/renderer.cpp)

### Why Direct3D is required

Select **Direct3D** as File Pilot’s renderer. The bridge starts drawing after File Pilot creates its Direct3D 11 device. It watches for File Pilot to present each frame so a cached image stays available while that frame uses it. With OpenGL selected, File Pilot uses its usual text handling. [Graphics hooks](src/graphics.cpp) · [Activation check](src/runtime.cpp)

## Editing a filename

- **Click or drag.** The bridge uses the DirectWrite layout to find the closest caret position on screen. It translates that position into a byte offset in the filename so File Pilot knows where to put the caret or end the selection.
- **Press an arrow key or Backspace.** In the supported rename paths, Left and Right follow the order you see on screen, even in a name that mixes English and Hebrew. Windows ICU finds characters that belong together. In `café.txt`, the `e` and its separately stored accent are one step for the arrow keys, one unit for Shift+Arrow to select, and can be deleted together with Backspace.

The bridge uses the same layout to draw the caret and highlight, so the selection you see lines up with the text File Pilot will edit. [Editor code](src/editor.cpp)

## Check that the bridge is active

Open the main menu. **`+ Unicode`** appears beside the version once the bridge has installed its hooks and Direct3D is ready. The marker takes the space normally used by the build date.

See the [README compatibility table](README.md#compatibility) for supported versions.

## Supporting another File Pilot build

Each profile pairs a renderer layout with an editor layout. Each layout selects reusable function records. A record keeps a function’s fingerprint together with its call locations, table references, or hook length where applicable. [Profile list](src/patterns/compatibility_profiles.h) · [Renderer records](src/patterns/renderer_patterns.h) · [Editor records](src/patterns/editor_patterns.h)

The signature finds the function. The next number is how many bytes to check, followed by the list of accepted SHA-256 checksums. Each address offset marks four bytes to clear in the copy before hashing. For example, an offset of `238` clears bytes 238 through 241, counting from zero at the start of the function.

If only measurement changes, add a measurement record with its new signature, checksum, hook length, and call offsets. Select it in a renderer layout that reuses the other function records, then pair that layout with the existing editor. The numbers beside calls point to the instruction where execution resumes after the call. If a call moves, update the record for the function that makes it.

Add another checksum to a shared record only if its other checks and runtime assumptions still apply to every pair that uses it. If a native field moves or the calling convention changes, update the code that reads the field or calls the function as part of supporting that layout.

Hook setup takes the address and the number of bytes to copy from the same verified function record. Those bytes must cover whole instructions that can run from the copied location. The current profiles share File Pilot's object field offsets. Windows DXGI interfaces have their own layout in the graphics code. [Private field offsets](src/binary_layout.h) · [Hook setup](src/hooks.cpp)

## Where to start in the source

| Task | Start here |
| --- | --- |
| Follow startup from verification through hook installation. | [dllmain.cpp](src/dllmain.cpp) |
| Add or check a layout and its rules. | [Compatibility profiles](src/patterns/compatibility_profiles.h) · [Resolver](src/compatibility.cpp) |
| Trace a label from measurement to the cached image. | [renderer.cpp](src/renderer.cpp) |
| Trace a keypress or click to a caret position. | [editor.cpp](src/editor.cpp) |
| See how the bridge tracks frames and returns to the original functions. | [Graphics](src/graphics.cpp) · [Hook setup](src/hooks.cpp) |
