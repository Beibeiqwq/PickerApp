#!/usr/bin/env bash
set -euo pipefail
umask 077

fail() {
  printf '%s\n' "$*" >&2
  exit 1
}

release_id=${1:-}
[[ $release_id =~ ^[0-9]{8}-[0-9]{6}-[0-9a-f]{8}$ ]] || fail 'Invalid release ID.'
app_name=picker-status-server
project_dir="$HOME/picker-robot-server"
stage_dir="$HOME/pickerapp-stage/$release_id"
release_dir="$project_dir/releases/$release_id"
server_dir="$release_dir/server"
upload_dir="$project_dir/server/uploads"
backup_dir="$HOME/pickerapp-backups/pre-cutover-$release_id"
local_url=http://127.0.0.1:8080
public_url=https://applet.alzg.cn

previous_dir=$(pm2 jlist | node -e '
  const apps = JSON.parse(require("node:fs").readFileSync(0, "utf8"));
  const matching = apps.filter(app => app.name === process.argv[1]);
  if (matching.length !== 1 || !matching[0].pm2_env?.pm_cwd) {
    console.error("Expected one existing PickerApp PM2 process.");
    process.exit(1);
  }
  process.stdout.write(matching[0].pm2_env.pm_cwd);
' "$app_name")
test -s "$previous_dir/.env" || fail "Missing active configuration at $previous_dir/.env"

printf 'Preparing release %s\n' "$release_id"
mkdir -p "$project_dir/releases"
mkdir "$release_dir"
mkdir "$server_dir" "$release_dir/web"
tar -xzf "$stage_dir/picker-server.tar.gz" -C "$server_dir" package.json package-lock.json src scripts schema.sql
tar -xzf "$stage_dir/picker-server.tar.gz" -C "$stage_dir" uploads/uxbox/images
tar -xzf "$stage_dir/picker-h5.tar.gz" -C "$release_dir/web"
test -s "$release_dir/web/index.html" || fail 'The H5 index.html is missing or empty.'

if [[ -f "$stage_dir/picker-studio.nginx.conf" && -f /etc/nginx/snippets/picker-studio-pilot.conf ]]; then
  sudo install -m 644 "$stage_dir/picker-studio.nginx.conf" /etc/nginx/snippets/picker-studio-pilot.conf
  sudo nginx -t
  sudo systemctl reload nginx
fi

install -m 600 "$previous_dir/.env" "$server_dir/.env"
sed -i -E '/^[[:space:]]*(export[[:space:]]+)?WEB_DIST_DIR[[:space:]]*=/d' "$server_dir/.env"
printf '\nWEB_DIST_DIR="%s"\n' "$release_dir/web" >> "$server_dir/.env"
mkdir "$server_dir/studio-web"
tar -xzf "$stage_dir/picker-studio-web.tar.gz" -C "$server_dir/studio-web"
if [[ -f "$stage_dir/studio.env" ]]; then
  sed -i -E '/^[[:space:]]*(export[[:space:]]+)?STUDIO_(PUBLIC_ORIGIN|APP_ORIGIN|GATEWAY_PORT|UPSTREAMS|RELAY_ENABLED|RELAY_PATH|RELAY_PROTOCOL_VERSION|RELAY_MAX_STREAMS_PER_VEHICLE|RELAY_MAX_FRAME_BYTES|RELAY_IDLE_TIMEOUT_SECONDS)[[:space:]]*=/d' "$server_dir/.env"
  cat "$stage_dir/studio.env" >> "$server_dir/.env"
fi

cd "$server_dir"
npm ci --omit=dev
node --check src/index.js
studio_probe=$(node --input-type=module <<'JS'
import 'dotenv/config';
import { studioConfig } from './src/studioGateway.js';

const studio = studioConfig(process.env);
if (studio?.upstreams.size) {
  console.log(studio.port, new URL(studio.origin).host, studio.upstreams.keys().next().value);
}
JS
)

schema_ready=$(node --input-type=module <<'JS'
import { pool } from './src/db.js';

try {
  const [[schema]] = await pool.query(`
    SELECT DATABASE() AS name,
      EXISTS (SELECT 1 FROM information_schema.TABLES
        WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'user_push_devices')
      AND (SELECT COUNT(*) FROM information_schema.COLUMNS
        WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'user_messages'
          AND ((COLUMN_NAME = 'app_push_status' AND COLUMN_DEFAULT = 'pending')
            OR COLUMN_NAME IN ('app_push_attempts', 'app_push_error_message',
              'app_push_next_attempt_at', 'app_push_sent_at'))) = 5
      AND EXISTS (SELECT 1 FROM information_schema.STATISTICS
        WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'user_messages'
          AND INDEX_NAME = 'idx_user_messages_app_pending') AS ready
  `);
  if (schema.name !== 'picker_app') throw new Error(`Unexpected database: ${schema.name}`);
  console.log(schema.ready);
} finally {
  await pool.end();
}
JS
)

printf 'Backing up picker_app to %s\n' "$backup_dir"
mkdir -p "$HOME/pickerapp-backups"
mkdir "$backup_dir"
sudo mysqldump --single-transaction --quick --no-tablespaces --databases picker_app > "$backup_dir/picker_app.sql.part"
test -s "$backup_dir/picker_app.sql.part" || fail 'Database backup is empty.'
mv "$backup_dir/picker_app.sql.part" "$backup_dir/picker_app.sql"
if [[ $schema_ready == 0 ]]; then
  npm run migrate-app-push
else
  printf 'App push schema already migrated.\n'
fi

npm run migrate-customer-features

mkdir -p "$upload_dir/uxbox/images"
cp -an "$stage_dir/uploads/uxbox/images/." "$upload_dir/uxbox/images/"
ln -s "$upload_dir" "$server_dir/uploads"

check_health() {
  curl -fsS --retry 8 --retry-connrefused --retry-delay 1 --connect-timeout 5 --max-time 10 "$1/health" > /dev/null
}

check_ready() {
  curl -fsS --retry 8 --retry-connrefused --retry-delay 1 --connect-timeout 5 --max-time 10 "$1/ready" > /dev/null
}

check_web() {
  local headers
  headers=$(curl -fsS --connect-timeout 5 --max-time 10 -D - -o /dev/null -H 'Accept: text/html' "$1/") &&
    grep -qi '^content-type: text/html' <<< "$headers"
}

start_app() {
  pm2 start /usr/bin/npm --name "$app_name" --cwd "$1" -- start
}

rollback() {
  local status=$?
  trap - EXIT
  printf 'Cutover failed. Restoring %s\n' "$previous_dir" >&2
  pm2 delete "$app_name" || true
  if start_app "$previous_dir" && check_health "$local_url" && pm2 save; then
    printf 'Previous release is healthy. Database backup: %s\n' "$backup_dir/picker_app.sql" >&2
  else
    printf 'Rollback failed. Check pm2 status and logs.\n' >&2
  fi
  exit "$status"
}

printf 'Switching PM2 from %s to %s\n' "$previous_dir" "$server_dir"
pm2 delete "$app_name"
trap rollback EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 143' TERM
npm run migrate-vehicle-binding
npm run migrate-studio-relay
start_app "$server_dir"
check_health "$local_url"
check_ready "$local_url"
check_web "$local_url"
if [[ -n "$studio_probe" ]]; then
  read -r studio_port studio_host studio_vehicle <<< "$studio_probe"
  studio_status=$(curl -sS --connect-timeout 5 --max-time 10 -o /dev/null -w '%{http_code}' \
    -H "Host: $studio_host" "http://127.0.0.1:$studio_port/studio/vehicles/$studio_vehicle/")
  [[ $studio_status == 403 ]] || fail "Studio gateway probe expected HTTP 403, got $studio_status."
fi
pm2 save
trap - EXIT HUP INT TERM

# Keep the healthy local release if an external HTTPS check fails.
if ! check_health "$public_url" || ! check_ready "$public_url" || ! check_web "$public_url"; then
  fail "Release $release_id is active, but the public HTTPS check failed. Check DNS, TLS and Nginx."
fi
printf 'Release %s is active. Public health, readiness and H5 checks passed.\n' "$release_id"
