# Upstream sync ledger

Tracks which commits from the **game repository upstream** (`sumeriangod/TokyoJungleRecomp`)
have been ported into this fork or intentionally skipped. Developer-only: not read by the
build, the launcher or RecompLauncher.

## Baseline

- upstream_repo: `https://github.com/sumeriangod/TokyoJungleRecomp.git`
- upstream_branch: `master`
- upstream_remote: `upstream`
- last_synced_upstream: 05e1c8f33d284dc8315c2bcdb81d514be328434f
- last_synced_tag: `v0.3.5`
- merge_base_note: Fork point is still `df0ac5a` (`v0.3.3`). The two commits below were
  **manually ported**, not merged or patch-identically cherry-picked, so `git merge-base`
  and `git cherry` still treat them as unmerged. Always use the baseline range and tables below.

Do not confuse this with:

- `engine/version.txt` / release `COMMIT` — this fork's own build commit, used by the launcher
  to decide whether `engine\` needs rebuilding.
- `$PinnedRecomp` in `scripts/tj_build_all.ps1` (`d7fff845aca42b5083791801a01d150f5f0ec18c`) —
  the pinned `sp00nznet/ps3recomp` runtime commit, unrelated to game-upstream sync.

## Ported upstream commits (after fork point `df0ac5a` / `v0.3.3`)

| Upstream commit | Tag | Local commit(s) | How it was integrated |
|---|---|---|---|
| `df788f7996c3333dcdb5a505acfc9932d28fcee2` (`Launcher: DLC button, adds the player's own DLC to the game`) | `v0.3.4` | `2b5e4c5`, `b2557fd` | Manual adaptation: DLC written to `<DataRoot>/engine/dlc` (read via `TJ_DLC_DIR`); `dlc.log` in `<DataRoot>/logs` in data mode (else next to launcher) plus a `dlc.log` tab in the built-in live log viewer; strings in `g_str_en`/`g_str_zh` rather than `g_names`; multi-select `.pkg` added to `pick_path` mode 3 while keeping `.iso` mode 2; `-play` still starts straight to game unless Shift is held (Shift overrides `-play`); RPCS3 download consent (`AllowRpcs3Download`) and shared log writes (`Write-LogLine`/`Add-LogStream`) preserved; `-Dlc` runs early via `k_setup_ps1` (local script in a source checkout, no git fetch). `b2557fd` fixed stray `+` markers in the `tj-edat-file.patch` hunk and added unified-diff hunk checks. |
| `05e1c8f33d284dc8315c2bcdb81d514be328434f` (`Build: works again after the game's folder is moved or renamed`) | `v0.3.5` | `2b5e4c5` | Same `CMakeCache.txt` `CMAKE_HOME_DIRECTORY` mismatch cleanup logic; placed after the local `fuse_spu_loops.py --runtime` line, before `cmake configure`. |

## Intentionally skipped upstream commits

None so far. Whenever a commit inside `<last_synced_upstream>..upstream/master` is deliberately
not taken, record its SHA and reason here **before** advancing `last_synced_upstream`.

## Next sync procedure

1. Fetch upstream commits and tags (remote `upstream` is already configured):

   ```bash
   git fetch upstream --tags
   ```

2. List new upstream commits after the recorded baseline:

   ```bash
   LAST=$(grep -E '^- last_synced_upstream:' docs/UPSTREAM.md | awk '{print $3}')
   git log --oneline --reverse "$LAST..upstream/master"
   ```

3. For each new commit:

   - **Clean, self-contained commits**: `git cherry-pick -x <sha>`.
     `-x` appends `(cherry picked from commit <sha>)` to the message; patch-identical commits
     are also recognized natively by `git cherry`.
   - **Commits needing adaptation** (especially `launcher.c`, `tj_build_all.ps1`,
     `recomplauncher.json`, `README.md` — this fork's bilingual UI, ISO support, 22-patch stack
     and `recompdata` layout diverge heavily there): port manually, put a
     `Upstream-Commit: <full upstream sha>` trailer in the commit message, and add a row to
     the Ported table above describing the adaptation.
   - **Commits deliberately skipped**: add SHA + reason to the Skipped table above. Never
     advance `last_synced_upstream` past a skipped commit without recording it there.

4. Once all listed commits are ported or recorded as skipped, update `last_synced_upstream`
   and `last_synced_tag` in the Baseline section to the reviewed `upstream/master` SHA/tag, and
   commit the ledger change as a separate `docs(sync): ...` commit.

5. Do **not** run a plain `git merge upstream/master` to sync: because earlier ports did not
   advance merge-base, it will re-conflict on already-ported files. A `git merge -s ours upstream/master`
   marker merge is only acceptable when the Ported + Skipped tables account for **every** commit
   in `<current merge-base>..upstream/master` (ours merges record skipped upstream changes as merged).
