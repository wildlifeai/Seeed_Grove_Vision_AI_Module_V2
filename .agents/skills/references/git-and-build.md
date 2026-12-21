# Git guardrails, building and flashing

This is a fork with an upstream, several worktrees and two firmware slots. Most of what goes
wrong here goes wrong before any code is compiled.

# 2. Git guardrails

* **Never rebase or force-push** the stacked feature branches, the stack breaks and
  reviewers' diff bases move.
* Review edits go on `review/<name>-<topic>` branches, not directly on shared feature
  branches; they are cherry-picked across after discussion.
* **Name a new branch `yymmdd_topic`**, the date it was created and a short topic (e.g.
  `260930_appCommsBugs`), and add a row for it to
  [`_Documentation/Branches/Branch_List.md`](../../../_Documentation/Branches/Branch_List.md)
  saying what it is for, so the reason for a branch is not forgotten. Same in `ww-hardware`.
* **A branch cut from someone else's branch gets its `Branch_List.md` row on `dev`**, not on
  that branch: their copy of the list may be older than `dev`'s, and a row added there makes
  their PR conflict when it merges (2 Oct 2026, #258 on top of #257).
* Ask the maintainer before pushing to any shared branch. Commit messages use
  conventional prefixes (`feat:`, `fix:`, `docs:`, `ci:`).
* **A merge into `dev` is a release to the dev firmware database.**
  `build_and_upload_firmware.yml` builds both images and uploads them at once (`main` goes to
  production). A change to a string the nRF or the app parses needs the matching nRF in that
  database first: on 8 Oct 2026 #260's `Motion` wake reached it while the database still held
  an nRF that only knew `MD `.
* **A branch can reach the dev firmware database without merging.** Run
  `build_and_upload_firmware.yml` by hand from the branch with `environment: dev`, which has no
  approval gate. It builds both images from the branch head in CI, so their versions are known
  to the catalogue, unlike a hand-built image. The app offers each camera the newest build in
  the catalogue, so **the next upload from anywhere replaces it**, including any merge into
  `dev` that lacks the branch's change. Used on 18 Dec 2026 to put the closed #325 on trial
  cameras before review.
* **Check whether the clone is shallow before any branch analysis.** A shallow clone makes
  `git merge-base` return *empty* rather than fail, so ahead/behind counts, fork points and
  overlap tables come out confidently wrong, and a trial merge dies with `refusing to merge
  unrelated histories`. Test with `test -f "$(git rev-parse --git-common-dir)/shallow"` and
  fix with `git fetch --unshallow`, about a minute. Two-dot `git diff A B` compares trees
  directly and stays correct either way.
* **Never commit build churn**: `prebuilt_libs/**/*.a` deltas, `we2_image_gen_local*/`
  outputs, stray `NUL` files, `obj_*` trees. Check `git status` before staging. The three
  archives a normal build recompiles (`libcommon.a`, `libfatfs.a`, `libtrustzone_cfg.a`)
  and `output.img` are untracked (#198), so a modified `.a` in `git status` now means
  something rebuilt a real input, e.g. `make WW500_FAST_LIBS=n`. Restore it, never commit
  it, unless the PR is a deliberate SDK or toolchain update labelled
  `intended-artifact-change`.

# 3. Build and flash invariants

* Toolchain is pinned: **Arm GNU 14.3.rel1**. Build under WSL/Linux;
  `make clean` between camera variants is **mandatory** (objects don't encode the `-D`
  flags). Both variants must build, a change that compiles for one only is broken.
  The PR gate (`check-ww500_md-app.yml`) also builds `ww500_minimal` in both variants (#248),
  so a change to shared code (the SDK, `library/`, the makefiles) has to keep that building too.
* **The RP3 build defines `USE_HM0360_MD` as well as `USE_RP3`** (the HM0360 is its motion
  detector); the HM0360 build defines only `USE_HM0360`. So `#ifdef USE_HM0360` leaves code
  out of the RP3 build, and `USE_HM0360 || USE_HM0360_MD` means "an HM0360 is fitted", not
  "it is the main camera". Motion detection code takes the combined test; main-camera
  choices test `USE_RP3` first (#211, #153; survey in
  `_Documentation/development reports/2026-10-02_useRP3Issues/`).
* **`make` runs image generation itself** (`ww500_md/mk/image_gen.mk`, RC24M profile) and
  writes both `output_case1_sec_wlcsp/output.img` and an 8.3 `VYMDDHMM.IMG` copy named for
  the variant (`R`/`H`). Do **not** run `we2_local_image_gen` by hand, it destroys the
  image make just built. No renaming between variants is needed.
* **A failed secure-boot certificate step does not fail the build**, and size only catches
  it on one variant. RP3 goes 487424 signed to 462848 certless; **HM0360 is 462848 either
  way**. So 462848 is both a good HM0360 image and an unsigned RP3 one. Check the build log
  for the `FileNotFoundError` traceback and that `secureboot_tool/cert/ICVSBContent.crt`
  exists. Never gitignore `secureboot_tool/cert/cfg/*.cfg`: they are hand-authored build
  inputs and nothing regenerates them.
* SD-card firmware files: **8.3 filenames** in `/MANIFEST` (FatFS has no LFN support).
  The `VYMDDHMM.IMG` name make emits already satisfies this.
* Device consoles: two USB serial ports, the Himax console is the one printing clean
  text at **921600 baud**; the other is the BLE debug UART. Probe for it every session
  (§5), never hard-code the COM number.
* **X-Modem is a normal bench path, not only recovery**, the way to get locally built
  images onto a device with no SD card. Each burn writes the **backup** slot and makes it
  active, so two consecutive burns fill both slots, and a final `switchslot` re-labels the
  one left behind. Runbook: `_Documentation/firmware_update_and_recovery.md`; the script
  timing that matters is in §5.
