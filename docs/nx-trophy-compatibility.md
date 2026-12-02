# Trophy compatibility on Switch

Open **Settings → Achievements → Compatibility → Scan All Games** from the launcher. The scan snapshots the disc and playlist entries, reads their PS1 boot executables and uses the existing rcheevos hash lookup. Local titles and serials come from DuckStation’s game list and bundled game database. A missing network response leaves the version’s support unknown. A title match is a search hint. The current playlist scan follows the initial disc.

**Analyze individual game** updates one entry in the saved library report. **Advanced executable comparison** also hashes the entire executable with SHA-256. Identical executable bytes on two different RA hashes produce a candidate when one copy has an official match. Disc assets, overlays, timing and later levels can still differ. Advanced analysis is opt-in and runs from the launcher.

**Compatibility status and coverage** displays official matches, validated local profiles, unsupported versions, read errors and unchecked entries. The official version list uses the separate RA Web API key when one has been provided. The client never sends that key to a profile source. [RA supported game files](https://api-docs.retroachievements.org/v1/get-game-hashes.html)

## Local profiles

The default manifest source is empty. A future publisher can host a static UTF-8 JSON document on HTTPS. Enter its URL followed by `#sha256=` and the SHA-256 of the exact file, obtained from that publisher through a trusted channel. **Download verified compatibility profiles** checks the digest, schema and rcheevos trigger syntax before caching it. Scan All Games fetches a configured manifest if it has not been cached. A new published digest can be selected without rebuilding DuckStation. No production profiles ship with this preview.

The schema has integer `schema` equal to 1, `kind` equal to `duckstation-nx-gameplay-validated` and an array named `profiles`. Each entry contains the following fields.

| Field | Meaning |
|---|---|
| `target_hash` | Lowercase 32-character RA hash for the tested target |
| `executable_sha256` | SHA-256 of the target's entire boot executable |
| `game_id` | Official source game ID |
| `patch_sha256` | SHA-256 of the exact, cached RA game-definition response |
| `gameplay_evidence_sha256` | Digest of the publisher's retained, reviewed gameplay evidence |
| `tested_core` | One object per required core achievement with its numeric `id` and validated rcheevos `condition` |

The manifest digest authenticates the selected bytes. A publisher is responsible for reviewing actual gameplay, retaining the referenced evidence and obtaining permission for any redistributed content. The client checks the downloaded source definition, exact executable, all core IDs and conditions. An evidence digest alone cannot establish gameplay coverage. Official hash additions follow the RetroAchievements approval and testing process. [Adding hashes](https://docs.retroachievements.org/guidelines/content/adding-hashes.html)

The cached original achievement definition must already exist for the source game. Exact official matches win. A validated variant runs only in **Local Offline Achievements**, in its own directory under `offline-achievements/compatibility/sets/<target_hash>`. The dashboard labels these collections **Unofficial local**. Account sessions always use the original disc hash and official rcheevos path. Local profile execution has no leaderboard submission, account upload or Hardcore mastery. A later positive official lookup retires the local activation marker and preserves the local history.

## Trace-assisted condition analysis

The advanced scan optionally reads `offline-achievements/support/traces/<target_hash>.json`. The root object contains `target_hash`, `executable_sha256`, `game_id`, `patch_sha256` and `scenes`. The scenes object maps each decimal achievement ID to an array of aligned gameplay clips. Each clip has `reference` and `target` objects mapping hexadecimal RAM byte addresses to arrays of sampled byte values, and `unlock_frame` giving the zero-based expected trigger frame or −1 for a negative control. Frames must be ordered and paired across releases.

The first analyzer handles direct byte comparisons. It requires a unique matching byte trajectory, at least one varying trajectory, positive and negative clips, and identical expected trigger timing under the bundled rcheevos evaluator. Missing samples, indirect operands and ambiguous trajectories yield no suggestion. Review results in `offline-achievements/support/drafts/<target_hash>.json`. Drafts cannot be loaded as published profiles. The scanner does not continuously record gameplay or upload RAM. Publisher review and representative playthroughs remain necessary for real versions. [rcheevos](https://github.com/RetroAchievements/rcheevos)

## Trophy progression

Bronze covers 1–5 points, Silver 10–25 and Gold 50 or more. Other values retain their original RA points and unlock conditions and still count toward completing the core set. Each completed nonempty core set earns one Platinum. Trophy XP equals the points on tiered trophies plus 100 for each Platinum. Each 100 XP advances a level. Existing local unlock timestamps are reused. The verified collection recognizes a signed-in game's previous unlocks when the official session loads, and new confirmations when its award response succeeds. Completion and Hardcore mastery are tracked separately. Locked details are hidden in the trophy collection.

Trophy icons use the project's existing Font Awesome font. The two-note and four-note sounds are synthesized for this port. The original achievement art and descriptions remain available. No Sony trophy artwork or audio recordings are included.
