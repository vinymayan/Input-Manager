#### YOU NEED CMAKE < 3.5 !

#### SETUP

CommonLibSSE-NG is a git submodule at `extern/CommonLibVR-ng` (branch `ng`). Clone with:

```sh
git clone --recurse-submodules <repo>
# or, in an existing clone:
git submodule update --init --recursive
```

#### WINDOWS ENVIRONMENT VARIABLES TO SET

1. **`VCPKG_ROOT`**: The path to your clone of [vcpkg](https://github.com/microsoft/vcpkg).
2. (optional) **`SKYRIM_FOLDER`**: path of your Skyrim Special Edition folder.
3. (optional) **`SKYRIM_MODS_FOLDER`**: path of the folder where your mods are.

#### THINGS TO EDIT

1. CMakeLists.txt
- **`AUTHORNAME`**
- **`MDDNAME`**
- (optional) Your plugin version. Default: `0.1.0.0`
2. vcpkg.json
- **`name`**: Your plugin's name.
- **`version-string`**: Your plugin version. Default: `0.1.0.0`

#### DOWN/UP TRIGGERS & SEQUENCES

**Down / Up triggers.** An action's main state can now be **Down** (5) or **Up** (6), each with a **Count** of 1 to 10.

- **Down×N** fires on the N-th press within the action's tap window, without waiting for release. It sends a release event when the key is let go.
- **Up×N** fires on the N-th release within the window. It sends no release event.
- The modifier of a Down/Up action can only be Ignore, Hold or Press.
- In the menu, pick *Down* or *Up* in the main state list and set *Count*.

**Sequences.** Each device (PC or Gamepad) of an action can switch to sequence mode with *Use sequence*.

- A sequence has 2 to 8 steps. Each step is a key with Tap (with a tap count), Hold or Press, for example `Tap E -> Hold E`.
- *Max time between steps* limits the gap between steps; `0` uses the action's tap window.
- While a sequence can still complete, a simple action bound to its first step waits. When the sequence completes, that action is dropped.
- While a device is in sequence mode, its key/modifier combo is kept but inactive.

**For mod authors.**

- **API V3** (`include/InputManagerAPI.h`): `RequestAPIV3()` / `RequestAPIDirectV3()`, `GetActionInfoV3` and `UpdateActionMappingV3` (raw states and sequences). There are new result codes, and messages 8089/8090 request and provide V3.
- **V1/V2** callers see a legacy projection: Down appears as Press, Up as Tap, and a sequence as its last step. Writing that projection back unchanged keeps the Down/Up state or the sequence. V1/V2 can never write states 5/6.
- **New Papyrus functions:** `GetActionKeyDataEx`, `UpdateActionMappingEx`, `GetActionSequence`, `GetActionSequenceStepGap`, `SetActionSequence` and `ClearActionSequence`.

**Compatibility:** older plugin versions do not understand action files that use states 5/6 or sequences.

#### LOGIC TESTS

The pure input logic (`src/InputLogic`) has a standalone test suite that does not need the game:

```sh
cmake -S tests -B build/tests
cmake --build build/tests --config Release
ctest --test-dir build/tests -C Release --output-on-failure
```

#### FEATURES
Automatically imports:
- [CLibUtil](https://github.com/powerof3/CLibUtil) by powerof3
- [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352) by Thiago099
