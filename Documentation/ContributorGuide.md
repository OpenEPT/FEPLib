# Contributor guide

Thank you for helping improve FEPLib. Contributions follow the usual GitHub fork and pull-request flow, the same as for the other OpenEPT repositories.

## Step 1: Fork the repository

1. Open [OpenEPT/FEPLib](https://github.com/OpenEPT/FEPLib).
2. Click **Fork** in the upper-right corner.

![Fork](img/fork.png)

3. GitHub creates a copy of the repository under your account.

## Step 2: Clone your fork

```bash
# Replace <your-username> with your GitHub username
git clone https://github.com/<your-username>/FEPLib.git
cd FEPLib
```

## Step 3: Create a branch

Name the branch after the type of contribution:

| Contribution | Branch name | Example |
|--------------|-------------|---------|
| New feature or port | `feature/<name>` | `feature/esp_idf_port` |
| Bug fix | `bug/<name>` | `bug/fix_zephyr_read_timeout` |
| Documentation only | `docs/<name>` | `docs/freertos_guide` |

```bash
git checkout -b feature/<name>
```

## Step 4: Make your changes

Read the [Integration guide](Integration.md) and, if you are adding hardware support, [Porting.md](Porting.md) first.

Where things go:

| Change | Location |
|--------|----------|
| Protocol / core logic | `Source/FEPLib/src/feplib.c`, `Source/FEPLib/include/` |
| Support for a new MCU, SDK or OS | `Source/FEPLib/port/<name>/` (never in the core) |
| 1.x compatibility | `Source/FEPLib/compat/` |
| Example projects | `Source/Examples/<Environment>/<project>/` |
| Documentation | `Documentation/` |
| Helper scripts | `Scripts/` |

Coding rules:

* **The core stays portable:** C99, no dynamic memory, no `stdio`, no OS or vendor headers, and no global state outside `feplib_t`. Anything hardware- or OS-specific belongs in a port.
* Public functions are `feplib_*` and return `feplib_status_t`. Configuration macros are `FEPLIB_CFG_*`, with a default in `feplib_config.h` (and, for Zephyr, a Kconfig entry).
* Document every public function, type and macro with Doxygen comments (`@brief`, `@param`, `@return`).
* Keep the wire protocol compatible with the probe firmware ([Protocol.md](Protocol.md)). If you need a protocol change, open an issue in both FEPLib and OpenEPT-Firmware first.
* Do not commit build output (`Debug/`, `build/`, `.pio/`) or credentials. Pass Wi-Fi passwords and similar values as build flags, or keep them in a local file that git ignores (e.g. `include/secrets.h`). In that case, commit a template with placeholder values (`secrets.h.example`) and explain in the README how to use it.
* Start every new source, build or script file with an SPDX license line, e.g. `/* SPDX-License-Identifier: Apache-2.0 */` or `# SPDX-License-Identifier: Apache-2.0`.

### Licensing of contributions

FEPLib is licensed under the [Apache License 2.0](../LICENSE). Under section 5 of that license, anything you submit in a pull request is contributed under the same license, unless you explicitly state otherwise. Only submit code you wrote yourself or code whose license is compatible with Apache-2.0 (Apache-2.0, MIT, BSD). GPL and LGPL code cannot be accepted. Third-party code must keep its original license header and be mentioned in [NOTICE](../NOTICE).

## Step 5: Test

Run what applies to your change before opening a pull request. CI runs all of it.

```bash
# Host unit tests (gcc/clang/MSVC)
cmake -S Source/FEPLib -B build/tests -DFEPLIB_BUILD_TESTS=ON
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure

# Bare-metal / FreeRTOS compile checks (arm-none-eabi-gcc on PATH)
FREERTOS_DIR=/path/to/FreeRTOS-Kernel Scripts/check_cross_compile.sh

# Arduino examples
pio run -d Source/Examples/Arduino/Esp12e_udp_example
# Needs include/secrets.h: copy include/secrets.h.example first if you do not have one
pio run -d Source/Examples/Arduino/Esp8266_wifi_energy

# Linux example (on Linux)
cmake -S Source/Examples/Linux/feplib_linux_example -B build/linux && cmake --build build/linux
```

A change to the core needs a unit test in `Source/FEPLib/test/`. The mock port records the exact bytes and SYNC edges, so tests can assert the wire output. A new port needs a hardware test with a probe; describe the board and setup in the pull request.

## Step 6: Commit

```bash
git add <files>
git commit -m "Short summary of the change"
```

## Step 7: Push to your fork

```bash
git push origin <branch-name>
```

## Step 8: Open a pull request

1. Open your fork on GitHub and switch to the branch you pushed.
2. Click **Compare & pull request**.

![Pull request](img/pull-request.png)

3. Make sure the base repository is `OpenEPT/FEPLib` and the base branch is `master`.
4. Give the pull request a descriptive title. In the description, say what changed, why, and how you tested it.
5. Add reviewers and submit.

## Step 9: Review

Maintainers review the pull request. Address feedback with additional commits on the same branch. Once the pull request is approved and CI is green, a maintainer merges it.

## Step 10: Keep your fork in sync

```bash
git remote add upstream https://github.com/OpenEPT/FEPLib.git
git fetch upstream
git checkout master
git merge upstream/master
```

## Releases (maintainers)

A release is a tag `vX.Y.Z` on master, following [semantic versioning](https://semver.org).

1. Set the new version in all four places, in one commit on master:
   - `Source/FEPLib/include/feplib.h`: `FEPLIB_VERSION_MAJOR`, `_MINOR`, `_PATCH` and `FEPLIB_VERSION_STRING`;
   - `Source/FEPLib/CMakeLists.txt`: `project(feplib VERSION ...)`;
   - `Source/FEPLib/library.json`: `"version"`.

   Also update the `zephyr-vX.Y.Z` examples in `README.md` and `Documentation/Integration.md`. The `zephyr` branch's README takes the version from `feplib.h` by itself.

   `python3 Scripts/check_version.py` prints the version when they agree, and CI runs it on every push.
2. Once CI has passed on that commit, tag it and push the tag:

   ```bash
   git tag -a v2.1.0 -m "FEPLib 2.1.0"
   git push origin v2.1.0
   ```

CI then runs again on the tag. It fails if the tag and the files disagree. If they agree, it tags the matching commit of the `zephyr` branch as `zephyr-v2.1.0`, which west manifests use to pin the release (`Scripts/tag_zephyr_release.sh`). A pushed release tag is never moved: to fix a release, make a new one.
