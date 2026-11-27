#!/bin/bash
# Publishes the relay's container image for a release, for x86_64 and arm64:
# ghcr.io/<owner>/controltogether-relay:<version>, and :latest unless it is a pre-release.
# The image holds nothing but the static files the relay-linux jobs built
# (scripts/relay/Dockerfile.release), so nothing is compiled here.
#
#   scripts/ci/relay-image.sh DIR      DIR holds controltogether-relay-<version>-linux-x86_64 and -linux-arm64
#
# Environment (all set by GitHub Actions):
#   GH_TOKEN            token that may write the repository's packages
#   GITHUB_REPOSITORY   owner/name
#   GITHUB_ACTOR        who logs in
#   GITHUB_REF_NAME     the tag, e.g. v1.2.3 (RELEASE_TAG overrides it)
#
# A new package on ghcr.io is private at first: make it public once, under the package's
# settings on GitHub (docs/releasing.md). Before 0.9.0 the image was <owner>/psrpt-relay; that
# one gets no new versions (no copy under the old name: a relay does not update itself, whoever
# runs it takes the new image by hand).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

DIR="${1:?usage: $0 DIR}"
TAG="${RELEASE_TAG:-${GITHUB_REF_NAME:-}}"
if [ -z "$TAG" ]; then
	echo "usage: RELEASE_TAG=v1.2.3 $0 DIR" >&2
	exit 1
fi
VERSION="${TAG#v}"
OWNER="$(echo "${GITHUB_REPOSITORY%%/*}" | tr '[:upper:]' '[:lower:]')"
IMAGE="ghcr.io/$OWNER/controltogether-relay"

CONTEXT="$(mktemp -d)"
cp "$DIR/controltogether-relay-$VERSION-linux-x86_64" "$CONTEXT/controltogether-relay-amd64"
cp "$DIR/controltogether-relay-$VERSION-linux-arm64" "$CONTEXT/controltogether-relay-arm64"
chmod 755 "$CONTEXT"/controltogether-relay-*

TAGS=(-t "$IMAGE:$VERSION")
case "$VERSION" in
	*-*) ;; # a pre-release does not become "latest"
	*) TAGS+=(-t "$IMAGE:latest") ;;
esac

echo "== Publishing $IMAGE:$VERSION"
echo "$GH_TOKEN" | docker login ghcr.io -u "${GITHUB_ACTOR:-$OWNER}" --password-stdin
docker buildx create --use --name controltogether-relay >/dev/null
docker buildx build --platform linux/amd64,linux/arm64 -f scripts/relay/Dockerfile.release \
	--label "org.opencontainers.image.source=https://github.com/$GITHUB_REPOSITORY" \
	--label "org.opencontainers.image.version=$VERSION" \
	--label "org.opencontainers.image.description=The relay for ControlTogether hosts: one server serves every guest" \
	--label "org.opencontainers.image.licenses=AGPL-3.0-only" \
	"${TAGS[@]}" --push "$CONTEXT"
docker buildx rm controltogether-relay >/dev/null || true
