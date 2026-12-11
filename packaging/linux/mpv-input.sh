# Resolve the distro drivers' --mpv-archive and --mpv-expected-sha256 inputs.
resolve_mpv_input() {
  local published_digest
  read -r published_digest mpv_archive_name < "$repo_root/packaging/mpv/linux-runtime.sha256"
  if [[ -n "$mpv_digest" && ! "$mpv_digest" =~ ^[[:xdigit:]]{64}$ ]]; then
    printf '%s\n' '--mpv-expected-sha256 requires exactly 64 hexadecimal digits.' >&2
    return 2
  fi
  mpv_digest="${mpv_digest:-$published_digest}"
  mpv_digest="${mpv_digest,,}"
  mpv_archive="${mpv_archive:-$repo_root/release-artifacts/$mpv_archive_name}"
  if [[ "$mpv_archive" != /* ]]; then mpv_archive="$PWD/$mpv_archive"; fi
  if [[ ! -f "$mpv_archive" ]]; then
    printf 'The bundled runtime archive is missing: %s\n' "$mpv_archive" >&2
    printf 'Run bash packaging/mpv/build-tls-archive.sh to produce %s.\n' "$mpv_archive_name" >&2
    printf 'For a local rebuild, pass --mpv-archive FILE and --mpv-expected-sha256 with the digest printed by the rebuild.\n' >&2
    return 1
  fi
}
