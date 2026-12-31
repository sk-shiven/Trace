# Trace - Contributing guide

Welcome to the **Trace** project. If you're reading this guide, that probably means you'd like to get involved and help build an open, screenless, phone-free GPS running puck and companion pipeline.

One of the core missions of Trace is to keep the pocket hardware minimal, power-efficient, and reliable while making post-run GPS cleanup, route mapping, and coaching transparent and hackable. We value all contributions across firmware, companion software, hardware/enclosure design, field testing, and documentation. The [Join the community](#1-join-the-community) section of this guide explains how to get started through GitHub Issues and Pull Requests.

## Table of contents

* [What do we work on](#what-do-we-work-on)
* [Before you start](#before-you-start)
* [Definition of done](#definition-of-done)
* [1. Join the community](#1-join-the-community)
* [2. Adopt an issue](#2-adopt-an-issue)
* [3. Research and verify against specs](#3-research-and-verify-against-specs)
* [4. Implement and test locally](#4-implement-and-test-locally)
* [5. Get feedback from reviewers](#5-get-feedback-from-reviewers)
* [6. Pass CI and maintainer review](#6-pass-ci-and-maintainer-review)
* [7. Submit a pull request](#7-submit-a-pull-request)
* [8. Field validation and release](#8-field-validation-and-release)

## What do we work on

Contributors collaborate across four core tracks in this repository:

Each feature or fix deliverable consists of the relevant components below:

* **Implementation** — Source code in `firmware/`, `companion/`, `web/`, or KiCad/CAD hardware files.
* **Tests & Verification** — C99 host unit tests (`firmware/tests/`), Python unit tests (`companion/tests/`), or hardware/field logs.
* **Specification Updates** — Updates to [`docs/PRD.md`](docs/PRD.md), [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md), [`docs/BINARY_FORMAT.md`](docs/BINARY_FORMAT.md), [`docs/BLE_PROTOCOL.md`](docs/BLE_PROTOCOL.md), or [`docs/HARDWARE_BOM.md`](docs/HARDWARE_BOM.md) whenever wire formats or pinouts change.
* **Roadmap Sync** — Checking off completed milestones in [`ROADMAP.md`](ROADMAP.md) and [`README.md`](README.md).
* **Sample Capture / Example** — Updated `.bin` fixtures or CLI/web usage examples so maintainers and contributors can reproduce behavior without hardware.

### Engineering tracks

Contributions are organized into four specialty areas:

* **Firmware Core & Board HALs (`firmware/`)** — Portable C99 FSM, packed binary logger, BLE sync protocol, and `nRF52840` (primary) / `ESP32-C3` hardware drivers.
* **Companion Pipeline & BLE Client (`companion/`)** — Live `bleak` GATT sync, `.bin` parser, 4-stage Strava-style cleanup, Haversine/split metrics, and SLM/LLM coaching.
* **Web & Mobile UI (`web/`, future `mobile/`)** — Browser `.bin` inspector, map rendering, and React Native / Flutter mobile companion.
* **Hardware, Enclosure & Field Testing (`docs/`)** — Schematic/PCB, 3D-printable puck case, power measurements, and real-world pocket runs.

### Roadmap, issues, and boards

All planned work is tracked in the repository roadmap and GitHub Issues. Use these to find an open task and track progress across phases:

* [Trace Roadmap & Engineering TODO](ROADMAP.md)
* [GitHub Issues list](https://github.com/sk-shiven/Trace/issues)
* [GitHub Pull Requests](https://github.com/sk-shiven/Trace/pulls)

## Before you start

Before starting work on a larger feature, check existing [GitHub Issues](https://github.com/sk-shiven/Trace/issues) and read [`docs/PRD.md`](docs/PRD.md) and [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) to align on system boundaries (especially the **"dumb logger, smart companion"** split and **`ACK`-before-delete** invariant).

We expect all contributors to be respectful, constructive, and collaborative in issues, PR reviews, and email correspondence.

### Time commitment

Trace is an open-source hardware and software project. Contributions can range from a 1-hour bug fix or test improvement to multi-week hardware HAL bring-up or mobile app milestones. If you claim an issue and later lose bandwidth to finish it, just leave a quick comment on the GitHub issue so someone else can pick it up—life, studies, and work always come first.

### People who are here to support you

* **Project Maintainer (`Shiven Kathuria`)** — Oversees architecture decisions, roadmap priorities, and final PR merges (`shiven.kath.work@gmail.com`).
* **Firmware Reviewers** — Review C99 core changes, strict `-Werror` compliance, `nRF52840` / `ESP32-C3` HAL drivers, and power-loss/flash safety.
* **Companion & ML Reviewers** — Review GPS geometry math, Kalman/RDP tuning, BLE packet framing, and SLM/LLM prompt schemas.
* **Field Testers** — Run with EVT hardware prototypes, capture `.bin` logs, and validate real-world TTFF and course distance accuracy.

### Reviews and triage rhythm

Most collaboration happens asynchronously on GitHub Issues and Pull Requests:

* **Issue triage** — New bugs, hardware notes, and feature proposals are tagged by track (`firmware`, `companion`, `hardware`, `docs`) and priority.
* **Design check-ins** — Significant changes to binary framing, BLE opcodes, or pinouts should be discussed in an Issue before writing code.
* **PR reviews** — Automated CI (`Trace CI`) verifies C99 host tests and Python unit tests on every PR before maintainer sign-off.

## Definition of done

A contribution is complete when:

1. It has progressed through the [contribution phases](#overview-of-the-contribution-phases).
2. All required deliverables (code, tests, and any affected docs/roadmap checkboxes) pass CI cleanly.

### Overview of the contribution phases

<table>
  <tr>
    <th>#</th>
    <th>Phase</th>
    <th>Your goals</th>
    <th>Definition of done</th>
  </tr>
  <tr>
    <td>1</td>
    <td><a href="#1-join-the-community">Join the community</a></td>
    <td><ul>
          <li>Star/fork <a href="https://github.com/sk-shiven/Trace">sk-shiven/Trace</a> and read the <a href="docs/PRD.md">PRD</a> and <a href="ROADMAP.md">Roadmap</a>.</li>
          <li>Pick a track (<code>firmware</code>, <code>companion</code>, <code>web/mobile</code>, or <code>hardware</code>) matching your interests.</li>
        </ul>
    </td>
    <td>You have a local clone passing <code>make -C firmware test</code> and Python <code>unittest</code>.</td>
  </tr>
  <tr>
    <td>2</td>
    <td><a href="#2-adopt-an-issue">Adopt an issue</a></td>
    <td><ul>
          <li>Browse <a href="https://github.com/sk-shiven/Trace/issues">GitHub Issues</a> or <a href="ROADMAP.md">ROADMAP.md</a>.</li>
          <li>Comment on an open issue (or open a new issue) to claim the task and avoid duplicate effort.</li>
        </ul>
    </td>
    <td>The issue is scoped and you have confirmed the approach if it touches protocols or hardware.</td>
  </tr>
  <tr>
    <td>3</td>
    <td><a href="#3-research-and-verify-against-specs">Research &amp; verify against specs</a></td>
    <td><ul>
          <li>Review <a href="docs/BINARY_FORMAT.md">Binary Format</a>, <a href="docs/BLE_PROTOCOL.md">BLE Protocol</a>, and <a href="docs/HARDWARE_BOM.md">Hardware BOM</a>.</li>
          <li>Verify pin assignments, struct packing, and power/flash constraints before coding.</li>
        </ul>
    </td>
    <td>Your implementation plan preserves Trace's core invariants and boundaries.</td>
  </tr>
  <tr>
    <td>4</td>
    <td><a href="#4-implement-and-test-locally">Implement &amp; test locally</a></td>
    <td><ul>
          <li>Create a feature branch and implement your changes cleanly.</li>
          <li>Write unit tests covering edge cases (e.g., CRC mismatch, truncated tail, GPS spikes).</li>
        </ul>
    </td>
    <td>Both local test suites pass with zero compiler warnings under <code>-Werror</code>.</td>
  </tr>
  <tr>
    <td>5</td>
    <td><a href="#5-get-feedback-from-reviewers">Get feedback from reviewers</a></td>
    <td><ul>
          <li>Open a Draft PR early if you want architecture or math feedback before polishing.</li>
          <li>Include sample CLI output, test logs, or hardware bench photos in the PR description.</li>
        </ul>
    </td>
    <td>Design questions are resolved and reviewers agree on the approach.</td>
  </tr>
  <tr>
    <td>6</td>
    <td><a href="#6-pass-ci-and-maintainer-review">Pass CI &amp; maintainer review</a></td>
    <td><ul>
          <li>Ensure GitHub Actions <code>Trace CI</code> passes across all software checks (<code>Firmware Core (C99)</code>, <code>Firmware Targets</code>, <code>Companion Pipeline (Python)</code>, <code>Web Dashboard (TypeScript)</code>, <code>Mobile Companion</code>, and <code>Cross-Layer Parity &amp; Repo Hygiene</code>).</li>
          <li>Verify documentation and <code>ROADMAP.md</code> checkboxes match your changes.</li>
        </ul>
    </td>
    <td>CI checks are green and maintainer review comments are addressed.</td>
  </tr>
  <tr>
    <td>7</td>
    <td><a href="#7-submit-a-pull-request">Submit a pull request</a></td>
    <td><ul>
          <li>Keep commits focused and reference the linked issue (e.g., <code>Closes #12</code>).</li>
          <li>Squash or tidy fixup commits if requested during review.</li>
        </ul>
    </td>
    <td>Maintainer approves and merges the PR into <code>main</code>.</td>
  </tr>
  <tr>
    <td>8</td>
    <td><a href="#8-field-validation-and-release">Field validation &amp; release</a></td>
    <td><ul>
          <li>Test merged firmware/companion changes on real hardware or sample <code>.bin</code> captures.</li>
          <li>Log any follow-up regressions or filter-tuning insights as new GitHub Issues.</li>
        </ul>
    </td>
    <td>Feature is verified in real-world usage and documented in release notes.</td>
  </tr>
</table>

## 1. Join the community

Getting started with Trace requires no special onboarding approvals—just clone the repo and run the local verification suite:

* **Repository:** [https://github.com/sk-shiven/Trace](https://github.com/sk-shiven/Trace)
* **Issues & Feature Proposals:** [https://github.com/sk-shiven/Trace/issues](https://github.com/sk-shiven/Trace/issues)
* **Direct Maintainer Contact:** `shiven.kath.work@gmail.com`

Run the baseline checks locally:

```sh
make -C firmware test
python3 -m unittest discover -s companion/tests -v
```

## 2. Adopt an issue

1. Browse [`ROADMAP.md`](ROADMAP.md) and open [GitHub Issues](https://github.com/sk-shiven/Trace/issues).
2. Comment on the issue you want to tackle so maintainers can assign it to you.
3. If your idea isn't listed yet, open a new issue describing the problem, proposed design, and which track (`firmware`, `companion`, `web`, `hardware`, or `docs`) it affects.

### Guidelines for choosing an issue

Ask yourself:
* Does this task match my current setup (host-only C/Python/Web work vs. physical `nRF52840`/`ESP32-C3` hardware on a bench)?
* Is it on the current priority path (`nRF52840` bring-up and Python/Web live BLE sync before mobile app and PCB)?
* Are the acceptance criteria clear in [`docs/PRD.md`](docs/PRD.md) or [`ROADMAP.md`](ROADMAP.md)?

### Priority levels

<table>
  <tr>
    <th>Priority</th>
    <th>Description</th>
  </tr>
  <tr>
    <td>Critical</td>
    <td><ul>
          <li>Data-loss or safety-invariant bugs (e.g., breaking CRC-32 verification, violating <code>ACK</code>-before-delete, or corrupting <code>12-byte</code> <code>GpsPoint</code> packing).</li>
          <li>CI failures blocking <code>main</code>.</li>
          <li><code>nRF52840</code> Phase 1 HAL blockers (buttons, GPS UART, flash persistence, BLE GATT).</li>
        </ul>
    </td>
  </tr>
  <tr>
    <td>High</td>
    <td><ul>
          <li>Python live <code>bleak</code> sync client (Phase 2) and Web Bluetooth / map tile support.</li>
          <li>Accuracy regressions in outlier rejection, stationary drift filtering, Kalman smoothing, or split math.</li>
          <li><code>ESP32-C3</code> HAL parity after <code>nRF52840</code> bring-up.</li>
        </ul>
    </td>
  </tr>
  <tr>
    <td>Medium</td>
    <td><ul>
          <li>Cross-platform mobile app scaffolding (React Native / Flutter) and local run history DB.</li>
          <li>SLM/LLM coaching provider integrations (Ollama, Gemini, OpenAI) and prompt refinements.</li>
          <li>KiCad PCB &amp; 3D-printed enclosure refinements.</li>
        </ul>
    </td>
  </tr>
  <tr>
    <td>Low</td>
    <td><ul>
          <li>Nice-to-have export formats, UI polish, and documentation clarifications.</li>
        </ul>
    </td>
  </tr>
</table>

## 3. Research and verify against specs

Before writing code, verify your design against Trace's invariants:
* **Keep `firmware/core/` portable:** Never include vendor SDK headers (`nrf.h`, `driver/gpio.h`, `Arduino.h`) inside `firmware/core/`. All hardware calls go through `TraceHal` in [`firmware/core/hal.h`](firmware/core/hal.h).
* **Preserve wire compatibility:** Never alter `GpsPoint` (`12 bytes`), `TraceSessionHeader` (`16 bytes`), or BLE opcodes without updating both C and Python structs and bumping the version in [`docs/BINARY_FORMAT.md`](docs/BINARY_FORMAT.md).
* **Protect flash data:** Never delete a stored run on the device until `CMD_ACK_SESSION` confirms a matching CRC-32.
* **Keep coaching compact:** Never send raw `(lat, lon)` arrays into SLM/LLM prompts—pass deterministic summary metrics only.

## 4. Implement and test locally

1. Branch from `main`:
   ```sh
   git checkout -b feat/nrf52840-hal
   ```
2. Keep C code strictly C99-compliant (`-std=c99 -Wall -Wextra -Werror -pedantic`).
3. Keep Python code stdlib-compatible for core pipeline modules (optional libraries like `bleak` must remain isolated or gracefully optional).
4. Run all verification checks before committing:
   ```sh
   make -C firmware test
   python3 -W error -m unittest discover -s companion/tests -v
   PYTHONPATH=companion python3 -m trace_pipeline.cli analyze samples/demo_run.bin --demo-history
   (cd web && npm ci && npm run lint && npm run typecheck && npm run test:coverage && npm run build)
   ```

## 5. Get feedback from reviewers

When opening a PR (or Draft PR), include:
* **What changed** and which issue/roadmap item it addresses.
* **Test evidence** (output from `make -C firmware test`, `unittest`, or bench capture logs if testing on hardware).
* **Spec impact** (confirm whether binary format, BLE protocol, or pinouts changed).

### Giving feedback to others

Keep code and spec reviews constructive, specific, and focused on correctness, power/memory budget, and clarity (see [Conventional Comments](https://conventionalcomments.org/)).

### Accepting feedback from others

Reviews exist to catch subtle embedded edge cases (flash wear, timer wraparound, BLE packet fragmentation, GPS drift corner cases). If you disagree with a suggestion, share measurements or test cases backing your approach.

## 6. Pass CI and maintainer review

Every Pull Request (including fork PRs from external contributors) automatically runs [`.github/workflows/ci.yml`](.github/workflows/ci.yml) and [`.github/workflows/codeql.yml`](.github/workflows/codeql.yml), path-scoped to the tracks touched by the PR (while pushes to `main` run the full suite):
* `Firmware Core (C99)` — runs `gcc -fanalyzer`, `clang --analyze`, and `cppcheck`; compiles and runs C99 host unit tests under `gcc`, `clang`, and `ASan + UBSan`; enforces `gcovr` line/branch coverage (`>= 85%`); runs `libFuzzer` (`ASan + UBSan`) on every `firmware/tests/fuzz_*.c` harness; and verifies `firmware/core/` contains no vendor SDK `#include`s.
* `Firmware Targets (Phase 1: nRF52840 & ESP32-C3)` — checks pin headers for duplicate GPIO assignments, compile-checks target HAL entrypoints, and runs PlatformIO builds when target `src/` exists.
* `Companion Pipeline (Python)` — runs `companion/tests/` with warnings as errors, installs the package, smoke-tests `trace simulate` / `analyze` / `sync` exports, runs `ruff check`, and enforces `>= 85%` coverage with `pytest` + `hypothesis` property-based fuzzing (`[ble,dev]`).
* `Companion Python 3.9 Compat` — verifies compatibility with the minimum supported Python version (`3.9`).
* `Web Dashboard (TypeScript)` — runs `npm ci`, `npm run lint` (`oxlint`), `npm run typecheck`, `npm run test:coverage` (including `fast-check` fuzzing and `>= 80%` threshold), and `npm run build` in `web/`.
* `Mobile Companion (Phase 4)` — automatically runs React Native / Expo or Flutter checks once `mobile/` is scaffolded.
* `Cross-Layer Parity & Repo Hygiene` — ensures no build artifacts or `.env` secrets are tracked and validates `samples/demo_run.bin` and `web/vercel.json`.
* `CodeQL` — runs GitHub CodeQL SAST across `c-cpp`, `python`, and `javascript-typescript`.

All required CI jobs must pass before merge. After merging to `main` (or pushing a `v*` tag), [`.github/workflows/cd.yml`](.github/workflows/cd.yml) packages the companion wheel/sdist and `web/dist` bundle, runs optional Vercel production deployment when secrets are configured, and publishes release assets on tagged releases.

## 7. Submit a pull request

1. Ensure `git status` contains no build artifacts (`firmware/build/`, `__pycache__/`, `.pio/`).
2. Reference the issue in your PR description (e.g., `Implements #4`).
3. Request review from `@sk-shiven`.

## 8. Field validation and release

Once merged, changes affecting real hardware or cleanup parameters are validated against `.bin` captures in real-world pocket runs. If you test a build on hardware, please share your `.bin` metrics, TTFF measurements, or battery curve findings in a GitHub Issue so we can tune defaults for everyone.
