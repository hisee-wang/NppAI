Pinned local browser libraries required for rich Markdown display:
- markdown-it.min.js
- highlight.min.js

The first UI baseline intentionally uses safe escaped plain-text fallback when these files are absent. Add vetted, pinned copies before distributing a feature-complete build. No third-party JavaScript is downloaded at runtime.
