# syntax=docker/dockerfile:1.7
#
# Commit image for island (tgfrerer/island). Small form on the org base image.
#   DOCKER_BUILDKIT=1 docker build -f mayhem/Dockerfile --build-arg COMMIT=$(git rev-parse HEAD) -t island .
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

# island's modules use git submodules the CI checkout does not include. The fuzzed modules need four
# of them; cache each at the commit upstream's gitlink pins, sha256-checked, under
# /opt/toolchains/deps/<name>-<commit>/src (SPEC §6.2 item 19). glm, jsmn and earcut.hpp are
# header-only; libtess2 is compiled by mayhem/build.sh with the module it belongs to.
USER root
RUN set -eu; \
    fetch() { name=$1; repo=$2; rev=$3; sha=$4; \
      d=/opt/toolchains/deps/${name}-$(echo $rev | cut -c1-8); mkdir -p "$d/src"; \
      curl -fsSL -o /tmp/dep.tgz "https://github.com/${repo}/archive/${rev}.tar.gz"; \
      echo "${sha}  /tmp/dep.tgz" | sha256sum -c -; \
      tar -xzf /tmp/dep.tgz --strip-components=1 -C "$d/src"; rm -f /tmp/dep.tgz; \
      chmod -R a+rX,go-w "$d"; }; \
    fetch glm      g-truc/glm         2d4c4b4dd31fde06cfffad7915c2b3006402322f 88b37e4062402ee43475c598d0e08af875e532f8bb61bf4c843cce138512b8b7; \
    fetch jsmn     zserge/jsmn        053d3cd29200edb1bfd181d917d140c16c1f8834 5df6181c38aef24ccc7453dc2ddbb7b3c84d771c3be768cbcba3fd544765975e; \
    fetch earcut   mapbox/earcut.hpp  ee3637f5c762e61fa96a9cec63b265148a1dc12d 67773440b91213f5212e36fce88f416329a8bf5ac30a3432eb536f76f9ccd655; \
    fetch libtess2 memononen/libtess2 fc52516467dfa124bdd967c15c7cf9faf02a34ca 0e7f8009e56c3fed93a87365ddcd231ce7cd0d12d439e7314995b8475c31ebf1

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
