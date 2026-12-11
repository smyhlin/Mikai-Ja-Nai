#!/usr/bin/env bash
# Install build dependencies in a disposable Ubuntu runner/container.
# The optional CA file bootstraps HTTPS before ca-certificates is installed.
set -euo pipefail

mikai_install_ubuntu_dependencies() {
  if (($# < 3)); then
    printf 'Usage: mikai_install_ubuntu_dependencies APT_CONFIG_DIR CA_FILE PACKAGE...\n' >&2
    return 2
  fi
  local apt_dir="$1" ca_file="$2"
  shift 2
  if [[ "$apt_dir" != /* || ! -d "$apt_dir" ]]; then
    printf 'APT configuration directory must exist and be absolute: %s\n' "$apt_dir" >&2
    return 2
  fi
  if [[ -n "$ca_file" && (! -f "$ca_file" || ! -r "$ca_file" || ! -s "$ca_file") ]]; then
    printf 'Trusted APT CA bundle is missing, unreadable or empty: %s\n' "$ca_file" >&2
    return 2
  fi

  # Support Jammy .list and Noble deb822 .sources without changing suites,
  # components, Signed-By, or any non-Ubuntu repository. Regional/Azure
  # archive mirrors use the canonical HTTPS endpoint.
  local source_file
  for source_file in "$apt_dir/sources.list" \
      "$apt_dir"/sources.list.d/*.list "$apt_dir"/sources.list.d/*.sources; do
    [[ -f "$source_file" ]] || continue
    sed -E -i \
      -e 's@https?://([[:alnum:]-]+\.)*archive\.ubuntu\.com/@https://archive.ubuntu.com/@g' \
      -e 's@http://security\.ubuntu\.com/@https://security.ubuntu.com/@g' \
      -e 's@http://ports\.ubuntu\.com/@https://ports.ubuntu.com/@g' \
      "$source_file" || return $?
  done

  local apt_options=(
    -o "Dir::Etc::sourcelist=$apt_dir/sources.list"
    -o "Dir::Etc::sourceparts=$apt_dir/sources.list.d"
    -o APT::Update::Error-Mode=any
    -o Acquire::Retries=3
    -o Acquire::http::Timeout=30
    -o Acquire::https::Timeout=30
    -o Acquire::https::Verify-Peer=true
    -o Acquire::https::Verify-Host=true
  )
  if [[ -n "$ca_file" ]]; then
    apt_options+=(-o "Acquire::https::CAInfo=$ca_file")
  fi

  # Do not rely on errexit: callers may invoke this function in an if/&&
  # context. Missing indexes must never flow into install or source builds.
  apt-get "${apt_options[@]}" update || return $?
  apt-get "${apt_options[@]}" install --no-install-recommends -y -- "$@"
}

if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
  ca_file=''
  if [[ "${1:-}" == '--ca-file' ]]; then
    if (($# < 3)); then
      printf 'Usage: %s [--ca-file FILE] PACKAGE...\n' "$0" >&2
      exit 2
    fi
    ca_file="$2"
    shift 2
  fi
  if (($# == 0)) || [[ "${1:-}" == '--help' || "${1:-}" == '-h' ]]; then
    printf 'Usage: %s [--ca-file FILE] PACKAGE...\n' "$0" >&2
    if (($# == 0)); then exit 2; fi
    exit 0
  fi
  mikai_install_ubuntu_dependencies /etc/apt "$ca_file" "$@"
fi
