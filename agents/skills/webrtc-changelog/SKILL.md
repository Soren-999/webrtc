---
name: webrtc-changelog
description: Generate a professional HTML changelog from WebRTC git logs. Automatically categorizes changes, includes a high-level summary, and provides detailed commit and review links.
---

# WebRTC Changelog Generator

`webrtc-changelog` automates the generation of a professional, categorized HTML
report for WebRTC changes.

## Workflow

To generate a changelog between two branches (e.g., `<branch1>` and
`<branch2>`):

1. **Fetch Git Log:** Execute
   `git log branch-heads/<branch1>..branch-heads/<branch2>` to retrieve the
   commit history.
2. **Generate Summary:** Analyze the retrieved git log and produce a high-level
   summary of the most significant changes. The summary MUST be formatted as an
   HTML unordered list (`<ul><li>...</li></ul>`) for best presentation in the
   report.
3. **Generate HTML Report:** Use the `generate_changelog.py` script to create
   the final report, injecting the generated HTML summary:
   ```bash
   python3 tools_webrtc/generate_changelog.py <branch1> <branch2> <output_file> --summary_text "<summary_html>"
   ```

## Features

### AI-Powered Summary

- High-level, one-pager overview of the release.
- Automatically includes commit and author statistics.

### Categorized Changes

- Automatically categorizes commits into: **API**, **Transport**, **Audio**,
  **Video**, **Signaling & Connectivity**, **Stats**, **Security**, and
  **Infrastructure**.
- Provides 📝 (Commit) and 🔍 (Review/Gerrit) links for each entry.
- Automatically converts `Bug:` references (e.g., `webrtc:123`, `chromium:456`,
  `b/789`) into hyperlinks.
