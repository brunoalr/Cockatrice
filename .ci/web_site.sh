#!/bin/bash
# Copyright (C) 2026 by Bruno Alexandre Rosa
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, see <https://www.gnu.org/licenses/>.

set -euo pipefail
# cd prints the directory it found through CDPATH, and that text would enter the hash
unset CDPATH

app_files=(cockatrice.js cockatrice.wasm qtloader.js qtlogo.svg)

sha256() {
  if command -v sha256sum >/dev/null; then
    sha256sum
  else
    shasum -a 256
  fi
}

require_files() {
  local dir=$1 file
  shift
  for file; do
    if [[ ! -s $dir/$file ]]; then
      echo "::error::$dir/$file is missing or empty"
      exit 1
    fi
  done
}

app_hash() {
  local dir=$1
  (cd "$dir" && cat "${app_files[@]}") | sha256 | cut -c1-16
}

keep_previous() {
  local url=${1%/} site=$2 response status live file
  local version='^[0-9a-f]{16}$' version_or_null='^("[0-9a-f]{16}"|null)$'
  if ! response=$(curl -sSL --retry 3 -w '%{http_code}' "$url/versions.json"); then
    echo "::error::cannot read $url/versions.json"
    exit 1
  fi
  status=${response: -3}
  case $status in
    404)
      echo "$url/versions.json is not there: no site yet, no previous version to keep"
      return
      ;;
    200) ;;
    *)
      echo "::error::$url/versions.json answered HTTP $status"
      exit 1
      ;;
  esac
  live=${response%???}
  previous=$(sed -nE 's/.*"current": *"([0-9a-f]{16})".*/\1/p' <<<"$live")
  if [[ ! $previous =~ $version ]]; then
    echo "::error::$url/versions.json names no current version"
    exit 1
  fi
  if [[ $previous == "$hash" ]]; then
    previous=$(sed -nE 's/.*"previous": *("[0-9a-f]{16}"|null).*/\1/p' <<<"$live")
    if [[ ! $previous =~ $version_or_null ]]; then
      echo "::error::$url/versions.json names no previous version"
      exit 1
    fi
    previous=${previous//\"/}
    if [[ $previous == null ]]; then
      previous=
      return
    fi
  fi
  mkdir "$site/app/$previous"
  for file in "${app_files[@]}"; do
    if ! curl -fsSL --retry 3 -o "$site/app/$previous/$file" "$url/app/$previous/$file"; then
      echo "::error::cannot download $url/app/$previous/$file"
      exit 1
    fi
  done
  if [[ $(app_hash "$site/app/$previous") != "$previous" ]]; then
    echo "::error::the files in $url/app/$previous/ do not match their version"
    exit 1
  fi
  if ! status=$(curl -sSL --retry 3 -w '%{http_code}' -o "$site/app/$previous/QT.txt" "$url/app/$previous/QT.txt"); then
    echo "::error::cannot read $url/app/$previous/QT.txt"
    exit 1
  fi
  case $status in
    200) ;;
    # A version published before this notice existed has none
    404) rm -f "$site/app/$previous/QT.txt" ;;
    *)
      echo "::error::$url/app/$previous/QT.txt answered HTTP $status"
      exit 1
      ;;
  esac
  echo "kept the previous version $previous from $url"
}

copy_fonts() {
  local from=$1 to=$2 name
  require_files "$from" index.txt
  mkdir "$to"
  while IFS= read -r name || [[ -n $name ]]; do
    if [[ -z $name ]]; then
      continue
    fi
    # The client fetches only plain names inside fonts/
    if [[ ! $name =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]]; then
      echo "::error::$from/index.txt lists '$name', which is not a plain file name"
      exit 1
    fi
    require_files "$from" "$name" "${name%.*}.LICENSE.txt"
    cp "$from/$name" "$from/${name%.*}.LICENSE.txt" "$to/"
  done <"$from/index.txt"
  cp "$from/index.txt" "$to/"
}

assemble() {
  local app=$1 database=$2 site=${3%/} previous_url=${4:-}
  local repo web worker hash source=${WEB_SITE_SOURCE_URL:-} relay=${WEB_SITE_RELAY_URL:-} fonts=${WEB_SITE_FONTS:-} previous=
  local source_edit relay_edit theme
  repo="$(dirname "$0")/.."
  web="$repo/cockatrice/web"
  worker="$web/coi-serviceworker.js"
  require_files "$app" "${app_files[@]}" QT.txt
  require_files "$database" cards.xml tokens.xml
  require_files "$web" index.html coi-serviceworker.js coi-serviceworker.LICENSE LICENSE.GPL3.txt
  require_files "$repo" LICENSE
  # The address goes into the page as it is
  if [[ -n $source && ! $source =~ ^https://[A-Za-z0-9./_-]+$ ]]; then
    echo "::error::WEB_SITE_SOURCE_URL is not a plain https address: $source"
    exit 1
  fi
  # The client takes the same addresses from the page
  if [[ -n $relay && ! $relay =~ ^(https://[A-Za-z0-9.-]+|http://(127\.0\.0\.1|localhost))(:[0-9]+)?/?$ ]]; then
    echo "::error::WEB_SITE_RELAY_URL is not an https host, or http on 127.0.0.1 or localhost, without a path: $relay"
    exit 1
  fi
  if [[ $(head -n 1 "$worker" | grep -oE '[0-9a-f]{64}') != "$(tail -n +2 "$worker" | sha256 | cut -c1-64)" ]]; then
    echo "::error::$worker differs from the upstream file its first line names"
    exit 1
  fi
  if [[ -n $(ls -A "$site" 2>/dev/null) ]]; then
    echo "::error::$site is not empty"
    exit 1
  fi

  mkdir -p "$(dirname "$site")"
  staging=$(mktemp -d "$site.XXXXXX")
  trap 'rm -rf "$staging"' EXIT
  # mktemp -d makes the directory private, and the site is published as it is
  chmod 755 "$staging"
  hash=$(app_hash "$app")
  mkdir -p "$staging/app/$hash"
  cp "${app_files[@]/#/$app/}" "$app/QT.txt" "$staging/app/$hash/"
  cp "$database/cards.xml" "$database/tokens.xml" "$worker" "$web/LICENSE.GPL3.txt" "$app/QT.txt" "$staging/"
  # With an extension a static host serves them as text; without one a browser downloads them
  cp "$web/coi-serviceworker.LICENSE" "$staging/coi-serviceworker.LICENSE.txt"
  cp "$repo/LICENSE" "$staging/LICENSE.txt"
  if [[ -n $source ]]; then
    echo "$source" >"$staging/SOURCE.txt"
    source_edit="s|@SOURCE@|$source|"
  else
    source_edit='/@SOURCE@/d'
  fi
  if [[ -n $relay ]]; then
    relay_edit="s|@RELAY@|$relay|"
  else
    relay_edit='/@RELAY@/d'
  fi
  sed -e "s|app/@HASH@/|app/$hash/|g" -e "$source_edit" -e "$relay_edit" "$web/index.html" >"$staging/index.html"
  if ! grep -q "app/$hash/" "$staging/index.html" || grep -q '@HASH@' "$staging/index.html"; then
    echo "::error::$web/index.html does not name app/@HASH@/"
    exit 1
  fi
  if [[ -n $fonts ]]; then
    copy_fonts "$fonts" "$staging/fonts"
  fi
  mkdir "$staging/sounds"
  for theme in "$repo/cockatrice/sounds"/*/; do
    cp -R "${theme%/}" "$staging/sounds/"
  done
  if [[ -n $previous_url ]]; then
    keep_previous "$previous_url" "$staging"
  fi
  if [[ -n $previous ]]; then
    previous="\"$previous\""
  else
    previous=null
  fi
  printf '{"current": "%s", "previous": %s}\n' "$hash" "$previous" >"$staging/versions.json"
  if [[ -d $site ]]; then
    rmdir "$site"
  fi
  mv "$staging" "$site"
  echo "assembled version $hash in $site"
}

self_test() {
  local work port
  work=$(mktemp -d)
  port=${WEB_SITE_TEST_PORT:-8138}
  # shellcheck disable=SC2064
  trap "rm -rf '$work'; { kill \${server:-} && wait \${server:-}; } 2>/dev/null || true" EXIT
  local script="$work/repo/.ci/web_site.sh" web="$work/repo/cockatrice/web" served="$work/served" out="$work/out"
  mkdir -p "$work/repo/.ci" "$web" "$work/app" "$work/database" "$served"
  cp "$0" "$script"
  cp "$(dirname "$0")"/../cockatrice/web/{index.html,coi-serviceworker.js,coi-serviceworker.LICENSE,LICENSE.GPL3.txt} "$web/"
  cp "$(dirname "$0")/../LICENSE" "$work/repo/"
  mkdir -p "$work/repo/cockatrice/sounds/Default"
  echo "fixture sound" >"$work/repo/cockatrice/sounds/Default/player_join.wav"
  echo "fixture" >"$work/repo/cockatrice/sounds/CMakeLists.txt"
  local file
  for file in "${app_files[@]}" QT.txt; do
    echo "fixture $file" >"$work/app/$file"
  done
  for file in cards.xml tokens.xml; do
    echo '<cockatrice_carddatabase version="4"></cockatrice_carddatabase>' >"$work/database/$file"
  done

  python3 "$(dirname "$0")/wasm_serve.py" "$port" "$served" >/dev/null &
  server=$!
  local attempt
  for ((attempt = 0; attempt < 20; attempt++)); do
    if (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null; then
      break
    fi
    sleep 0.5
  done
  if ! kill -0 "$server" 2>/dev/null; then
    echo "self-test FAILED: no fixture server on port $port"
    return 1
  fi
  local url="http://127.0.0.1:$port"

  assembles() {
    if ! bash "$script" "$@" >"$out" 2>&1; then
      echo "self-test FAILED: assembling $3 failed:"
      cat "$out"
      return 1
    fi
  }
  refuses() {
    local what=$1
    shift
    if bash "$script" "$@" >"$out" 2>&1; then
      echo "self-test FAILED: $what was assembled"
      return 1
    fi
  }
  versions_of() {
    local site=$1
    ls "$site/app"
  }

  local a
  a=$(cd "$work/app" && cat "${app_files[@]}" | sha256 | cut -c1-16)
  assembles "$work/app" "$work/database" "$work/a"
  for file in index.html coi-serviceworker.js coi-serviceworker.LICENSE.txt LICENSE.txt LICENSE.GPL3.txt QT.txt versions.json \
    cards.xml tokens.xml "${app_files[@]/#/app/$a/}" "app/$a/QT.txt"; do
    if [[ ! -s $work/a/$file ]]; then
      echo "self-test FAILED: the site has no $file"
      return 1
    fi
  done
  if [[ $(versions_of "$work/a") != "$a" ]]; then
    echo "self-test FAILED: the site holds versions '$(versions_of "$work/a")', expected $a"
    return 1
  fi
  if [[ $(cd "$work/a" && find sounds -type f) != sounds/Default/player_join.wav ]]; then
    echo "self-test FAILED: the site's sounds are $(cd "$work/a" && find sounds -type f)"
    return 1
  fi
  if ! grep -q "src=\"app/$a/cockatrice.js\"" "$work/a/index.html" || grep -q '@HASH@' "$work/a/index.html"; then
    echo "self-test FAILED: index.html does not load app/$a/"
    return 1
  fi
  if [[ $(<"$work/a/versions.json") != "{\"current\": \"$a\", \"previous\": null}" ]]; then
    echo "self-test FAILED: versions.json holds $(<"$work/a/versions.json")"
    return 1
  fi
  if ! (cd "$work" && CDPATH=$work bash "$script" app database a-cdpath >"$out" 2>&1); then
    echo "self-test FAILED: assembling with CDPATH exported failed: $(<"$out")"
    return 1
  fi
  if [[ $(versions_of "$work/a-cdpath") != "$a" ]]; then
    echo "self-test FAILED: with CDPATH exported the site holds versions '$(versions_of "$work/a-cdpath")', expected $a"
    return 1
  fi

  echo '<cockatrice_carddatabase version="4"><cards/></cockatrice_carddatabase>' >"$work/database/cards.xml"
  assembles "$work/app" "$work/database" "$work/a-database"
  if [[ $(versions_of "$work/a-database") != "$a" ]]; then
    echo "self-test FAILED: a database change changed the version"
    return 1
  fi

  cp -R "$work/app" "$work/app-b"
  printf '\0' >>"$work/app-b/cockatrice.wasm"
  echo "another Qt" >"$work/app-b/QT.txt"
  cp -R "$work/a" "$served/a"
  assembles "$work/app-b" "$work/database" "$work/b" "$url/a"
  if [[ $(<"$work/b/app/$a/QT.txt") != "fixture QT.txt" || $(<"$work/b/QT.txt") != "another Qt" ]]; then
    echo "self-test FAILED: each version must keep its own QT.txt, and the site's must be the current one"
    return 1
  fi
  cp -R "$work/a" "$served/a-without-notice"
  rm "$served/a-without-notice/app/$a/QT.txt"
  assembles "$work/app-b" "$work/database" "$work/b-older-site" "$url/a-without-notice"
  if [[ ! -s $work/b-older-site/app/$a/cockatrice.wasm || -e $work/b-older-site/app/$a/QT.txt ]]; then
    echo "self-test FAILED: a live version published without QT.txt was not kept"
    return 1
  fi
  local b
  b=$(<"$work/b/versions.json")
  b=${b#*\"current\": \"}
  b=${b%%\"*}
  if [[ $b == "$a" ]]; then
    echo "self-test FAILED: an application change kept the version"
    return 1
  fi
  if [[ $(versions_of "$work/b") != "$(printf '%s\n' "$a" "$b" | sort)" ]]; then
    echo "self-test FAILED: the site holds versions '$(versions_of "$work/b")', expected $a and $b"
    return 1
  fi
  if [[ $(<"$work/b/versions.json") != "{\"current\": \"$b\", \"previous\": \"$a\"}" ]]; then
    echo "self-test FAILED: versions.json holds $(<"$work/b/versions.json")"
    return 1
  fi
  for file in "${app_files[@]}"; do
    if ! cmp -s "$work/a/app/$a/$file" "$work/b/app/$a/$file"; then
      echo "self-test FAILED: the previous version's $file changed on the way"
      return 1
    fi
  done

  assembles "$work/app" "$work/database" "$work/a-again" "$url/a"
  if [[ $(versions_of "$work/a-again") != "$a" ]] || [[ $(<"$work/a-again/versions.json") != *'"previous": null}' ]]; then
    echo "self-test FAILED: a site over its own version holds '$(versions_of "$work/a-again")': $(<"$work/a-again/versions.json")"
    return 1
  fi
  cp -R "$work/b" "$served/b"
  assembles "$work/app-b" "$work/database" "$work/b-again" "$url/b"
  if [[ $(versions_of "$work/b-again") != "$(versions_of "$work/b")" ]] || [[ $(<"$work/b-again/versions.json") != "$(<"$work/b/versions.json")" ]]; then
    echo "self-test FAILED: a site over its own version with a previous one holds '$(versions_of "$work/b-again")': $(<"$work/b-again/versions.json")"
    return 1
  fi
  cp -R "$work/b" "$served/b-garbled"
  echo "{\"current\": \"$b\", \"previous\": \"x\"}" >"$served/b-garbled/versions.json"
  refuses "a site over its own version with a garbled previous one" "$work/app-b" "$work/database" "$work/x9" "$url/b-garbled"
  if ! grep -q 'names no previous version' "$out"; then
    echo "self-test FAILED: a garbled previous version was not named: $(<"$out")"
    return 1
  fi

  assembles "$work/app" "$work/database" "$work/first" "$url/nothing"
  if [[ $(<"$work/first/versions.json") != *'"previous": null}' ]]; then
    echo "self-test FAILED: a site with no live site before it holds $(<"$work/first/versions.json")"
    return 1
  fi

  cp -R "$work/a" "$served/incomplete"
  rm "$served/incomplete/app/$a/qtlogo.svg"
  refuses "a site over a live site that lacks a file of its version" "$work/app-b" "$work/database" "$work/x1" "$url/incomplete"
  if [[ -e $work/x1 ]] || ls -d "$work"/x1.* >/dev/null 2>&1; then
    echo "self-test FAILED: a failed assembly left $(ls -d "$work"/x1*) behind"
    return 1
  fi
  mkdir "$work/x10"
  refuses "a site over a live site that lacks a file of its version" "$work/app-b" "$work/database" "$work/x10" "$url/incomplete"
  if [[ ! -d $work/x10 ]] || [[ -n $(ls -A "$work/x10") ]] || ls -d "$work"/x10.* >/dev/null 2>&1; then
    echo "self-test FAILED: a failed assembly into an empty directory left $(ls -d "$work"/x10*) changed"
    return 1
  fi
  assembles "$work/app" "$work/database" "$work/x10"
  cp -R "$work/a" "$served/altered"
  printf '\0' >>"$served/altered/app/$a/qtloader.js"
  refuses "a site over a live site whose files do not match its version" "$work/app-b" "$work/database" "$work/x2" "$url/altered"
  mkdir "$served/garbled"
  echo 'not json' >"$served/garbled/versions.json"
  refuses "a site over a live site with a garbled versions.json" "$work/app-b" "$work/database" "$work/x3" "$url/garbled"
  refuses "a site over an unreachable live site" "$work/app-b" "$work/database" "$work/x4" "http://127.0.0.1:9"
  local status=0
  bash "$script" "$work/app" "$work/database" "$work/x8" "" >"$out" 2>&1 || status=$?
  if [[ $status != 3 ]] || [[ -e $work/x8 ]]; then
    echo "self-test FAILED: an empty previous site URL ended with $status, expected the usage and 3"
    return 1
  fi

  if grep -qE '@SOURCE@|Source code' "$work/a/index.html" || [[ -e $work/a/SOURCE.txt ]]; then
    echo "self-test FAILED: a site without a source address still names one"
    return 1
  fi
  local source=https://example.org/source/tree/0123abc
  WEB_SITE_SOURCE_URL=$source assembles "$work/app" "$work/database" "$work/sourced"
  if ! grep -q "href=\"$source\"" "$work/sourced/index.html" || [[ $(<"$work/sourced/SOURCE.txt") != "$source" ]]; then
    echo "self-test FAILED: the site does not link its source address $source"
    return 1
  fi
  WEB_SITE_SOURCE_URL='https://example.org/"><script>' refuses "a site with a source address that is not a plain https address" \
    "$work/app" "$work/database" "$work/x12"

  if grep -qE '@RELAY@|cockatrice-relay' "$work/a/index.html"; then
    echo "self-test FAILED: a site without a relay address still names one"
    return 1
  fi
  WEB_SITE_RELAY_URL='' assembles "$work/app" "$work/database" "$work/relay-empty"
  if grep -qE '@RELAY@|cockatrice-relay' "$work/relay-empty/index.html"; then
    echo "self-test FAILED: an empty relay address still shows in the site"
    return 1
  fi
  local relay=https://relay.example.test
  WEB_SITE_RELAY_URL=$relay assembles "$work/app" "$work/database" "$work/relayed"
  if [[ $(grep -c 'name="cockatrice-relay"' "$work/relayed/index.html") != 1 ]] ||
    ! grep -q "<meta name=\"cockatrice-relay\" content=\"$relay\">" "$work/relayed/index.html" ||
    grep -q '@RELAY@' "$work/relayed/index.html"; then
    echo "self-test FAILED: the site does not carry the relay address $relay"
    return 1
  fi
  if [[ $(versions_of "$work/relayed") != "$a" ]]; then
    echo "self-test FAILED: a relay address changed the version to $(versions_of "$work/relayed")"
    return 1
  fi
  local accepted=0
  for relay in https://relay.example.test:8443 https://relay.example.test/ http://127.0.0.1:8787 http://localhost:8787; do
    WEB_SITE_RELAY_URL=$relay assembles "$work/app" "$work/database" "$work/relay-ok-$((accepted++))"
  done
  for relay in 'https://relay.example/"><script>' 'https://relay example' 'https://relay.example?x=1' 'https://relay.example/#x' \
    'https://relay.example/a|b' 'http://relay.example' 'http://127.0.0.1.example' 'ftp://relay.example' 'javascript:alert(1)' \
    'https://' 'relay.example' 'https://relay.example/v1' 'https://relay.example/v1/' 'https://user@relay.example'; do
    WEB_SITE_RELAY_URL=$relay refuses "a site with the relay address '$relay'" "$work/app" "$work/database" "$work/x19"
    if ! grep -q 'WEB_SITE_RELAY_URL is not' "$out"; then
      echo "self-test FAILED: the relay address '$relay' was not named: $(<"$out")"
      return 1
    fi
  done
  if [[ -e $work/x19 ]] || ls -d "$work"/x19.* >/dev/null 2>&1; then
    echo "self-test FAILED: a refused relay address left $(ls -d "$work"/x19*) behind"
    return 1
  fi

  if [[ -e $work/a/fonts ]]; then
    echo "self-test FAILED: a site assembled without fonts has a fonts directory"
    return 1
  fi
  local fonts="$work/fonts"
  mkdir "$fonts"
  printf 'a.ttf\n\nb.ttc\n' >"$fonts/index.txt"
  for file in a.ttf a.LICENSE.txt b.ttc b.LICENSE.txt unlisted.ttf; do
    echo "fixture $file" >"$fonts/$file"
  done
  WEB_SITE_FONTS=$fonts assembles "$work/app" "$work/database" "$work/fonts-site"
  if [[ $(cd "$work/fonts-site/fonts" && echo ./*) != "./a.LICENSE.txt ./a.ttf ./b.LICENSE.txt ./b.ttc ./index.txt" ]]; then
    echo "self-test FAILED: the site's fonts directory holds $(cd "$work/fonts-site/fonts" && echo ./*)"
    return 1
  fi
  for file in index.txt a.ttf b.LICENSE.txt; do
    if ! cmp -s "$fonts/$file" "$work/fonts-site/fonts/$file"; then
      echo "self-test FAILED: fonts/$file changed on the way"
      return 1
    fi
  done
  rm "$fonts/b.LICENSE.txt"
  WEB_SITE_FONTS=$fonts refuses "a site with a font without its licence" "$work/app" "$work/database" "$work/x16"
  if ! grep -q 'b.LICENSE.txt is missing' "$out"; then
    echo "self-test FAILED: the missing font licence was not named: $(<"$out")"
    return 1
  fi
  printf 'a.ttf\n../cards.xml\n' >"$fonts/index.txt"
  WEB_SITE_FONTS=$fonts refuses "a site whose font list names a file outside fonts/" "$work/app" "$work/database" "$work/x17"
  if ! grep -q "lists '../cards.xml', which is not a plain file name" "$out"; then
    echo "self-test FAILED: the font list entry outside fonts/ was not named: $(<"$out")"
    return 1
  fi
  rm "$fonts/index.txt"
  WEB_SITE_FONTS=$fonts refuses "a site with fonts but no font list" "$work/app" "$work/database" "$work/x18"
  if ! grep -q 'fonts/index.txt is missing' "$out"; then
    echo "self-test FAILED: the missing font list was not named: $(<"$out")"
    return 1
  fi

  cp -R "$work/app" "$work/app-no-notice"
  rm "$work/app-no-notice/QT.txt"
  refuses "a site without the application's QT.txt" "$work/app-no-notice" "$work/database" "$work/x14"
  if ! grep -q 'QT.txt' "$out"; then
    echo "self-test FAILED: the missing QT.txt was not named: $(<"$out")"
    return 1
  fi

  cp -R "$work/app" "$work/app-incomplete"
  rm "$work/app-incomplete/qtloader.js"
  refuses "a site without qtloader.js" "$work/app-incomplete" "$work/database" "$work/x5"
  refuses "a site into a directory that is not empty" "$work/app" "$work/database" "$work/a"
  sed -i.orig '2s/^/ /' "$web/coi-serviceworker.js"
  refuses "a site with an altered isolation worker" "$work/app" "$work/database" "$work/x6"
  if ! grep -q 'coi-serviceworker.js' "$out"; then
    echo "self-test FAILED: the altered isolation worker was not named: $(<"$out")"
    return 1
  fi
  mv "$web/coi-serviceworker.js.orig" "$web/coi-serviceworker.js"
  rm "$web/coi-serviceworker.LICENSE"
  refuses "a site without the isolation worker's licence" "$work/app" "$work/database" "$work/x11"
  if ! grep -q 'coi-serviceworker.LICENSE' "$out"; then
    echo "self-test FAILED: the missing licence was not named: $(<"$out")"
    return 1
  fi
  cp "$(dirname "$0")/../cockatrice/web/coi-serviceworker.LICENSE" "$web/"
  rm "$work/repo/LICENSE"
  refuses "a site without the licence" "$work/app" "$work/database" "$work/x13"
  if ! grep -q '/\.\./LICENSE is missing' "$out"; then
    echo "self-test FAILED: the missing licence was not named: $(<"$out")"
    return 1
  fi
  cp "$(dirname "$0")/../LICENSE" "$work/repo/"
  rm "$web/LICENSE.GPL3.txt"
  refuses "a site without the GPL version 3 text" "$work/app" "$work/database" "$work/x15"
  if ! grep -q 'LICENSE.GPL3.txt' "$out"; then
    echo "self-test FAILED: the missing GPL version 3 text was not named: $(<"$out")"
    return 1
  fi
  rm "$web/coi-serviceworker.js"
  refuses "a site without the isolation worker" "$work/app" "$work/database" "$work/x7"
  if ! grep -q 'coi-serviceworker.js' "$out"; then
    echo "self-test FAILED: the missing isolation worker was not named: $(<"$out")"
    return 1
  fi
  echo "self-test passed"
}

case "${1:-}" in
  --self-test)
    self_test
    ;;
  *)
    if [[ $# != 3 && $# != 4 ]] || [[ $1 == -* ]] || [[ $# == 4 && -z $4 ]]; then
      echo "usage: $0 <app-dir> <database-dir> <site-dir> [<previous-site-url>] | --self-test" >&2
      exit 3
    fi
    assemble "$@"
    ;;
esac
