#!/bin/bash
# Double-click to put Theia in a git repository and push it to GitHub.
# Safe to run again later: it commits whatever changed and pushes.
cd "$(dirname "$0")"
export PATH="/usr/local/bin:/opt/homebrew/bin:$PATH"

read -r -p "Your GitHub username: " GH_USER
if [ -z "$GH_USER" ]; then echo "No username given. Nothing done."; exit 1; fi
REPO="https://github.com/$GH_USER/Theia"

# Point the manifest at the repository (the VCV Library reads sourceUrl).
tmp="$(mktemp)"
if jq --arg u "$REPO" '.sourceUrl=$u | .pluginUrl=$u | .manualUrl=($u+"#readme") | .changelogUrl=($u+"/commits/main")' plugin.json > "$tmp"; then
	cat "$tmp" > plugin.json
fi
rm -f "$tmp"

[ -d .git ] || git init -b main
git add -A
git commit -m "Theia $(jq -r .version plugin.json)" || echo "(nothing new to commit)"
git branch -M main
git remote get-url origin >/dev/null 2>&1 || git remote add origin "$REPO.git"

# Create the GitHub repository if the gh tool is installed and signed in.
if command -v gh >/dev/null && gh auth status >/dev/null 2>&1; then
	if ! gh repo view "$GH_USER/Theia" >/dev/null 2>&1; then
		read -r -p "Create PUBLIC repository $GH_USER/Theia on GitHub now? [y/N] " yn
		if [ "$yn" = "y" ] || [ "$yn" = "Y" ]; then
			gh repo create "$GH_USER/Theia" --public --description "Analog-style video synthesis modules for VCV Rack"
		fi
	fi
fi

echo
if git push -u origin main; then
	echo
	echo "Pushed to $REPO"
	echo "Commit hash for the VCV Library thread:"
	git rev-parse HEAD
else
	echo
	echo "Push failed. Either the repository $REPO does not exist yet (create it at"
	echo "https://github.com/new, name Theia, Public, with NO readme/license/gitignore),"
	echo "or git on this Mac is not signed in to GitHub. Then run this again."
fi
