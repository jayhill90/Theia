# VCV Library: publishing an update

Theia is in the Library. The plugin's thread is https://github.com/VCVRack/library/issues/1076

To publish a new version:

1. Raise `"version"` in `plugin.json` and add a section to `CHANGELOG.md`.
2. Push, and wait for the GitHub Actions build to pass on all platforms.
3. Post a comment in the thread with the version and the full commit hash (not a branch name):

       Theia <version>
       Commit: <full commit hash, from `git rev-parse HEAD`>

A Library maintainer builds that commit and replies when it is published.
