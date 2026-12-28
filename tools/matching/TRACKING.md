# Steam PC tracking

The decomp workflow runs on pushes to decomp. Both READMEs display the same map from this branch. The hosted job validates the inventory and exports the last recorded regional measurements. The first snapshot comes from data/PROGRESS.md. Its function count predates the split at 0x424080. The split preserved the byte count. Only individual matches documented in lib_matches.csv are seeded. Unknown means unverified, including routines already counted in aggregate. Remaining lists unmatched and unknown entries, with game functions first and largest sizes first.

## Full verification

Use an isolated, disposable Windows runner restricted to trusted decomp pushes. Configure Python, VC7.1, the unpacked reference PE and objdump as described in data/README.md. Install the compiler and reference outside the checkout. Set OR2_EXE, OR2_VC71 and OBJDUMP on the runner and set the repository variable OR2_MATCH_RUNNER to its unique runner label. Keep the reference and compiler private. Never run unreviewed contributions on that runner.

For the same check locally from the root run

    python tools/matching/test_tracker.py
    python tools/matching/mtool.py diff
    python tools/matching/tracker.py verify

Use a clean build directory and a full diff. The exporter reuses mtool's exact comparisons, import thunks and static library matches. It rejects drops in either regional count and the loss or resizing of any previously recorded matched address. Review inventory changes separately. The workflow refreshes the checked-in results on decomp only when output changes. No force pushes. Keep generated files under workflow control.

## ByteMatch

On https://bytematch.dev register Gh4zi/or2-mod and set the tracked default branch to decomp, workflow bytematch.yml and version SteamPC. Keep the standard VERSION_report artifact pattern. The objdiff JSON has one unit per region. Function details appear for regions with complete status information. No executable bytes are included. The site may take one polling interval after registration. GitHub's default branch remains main.
