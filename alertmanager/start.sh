#!/bin/sh
# Alertmanager cannot read environment variables, so this script writes its
# configuration from them. /tmp is in memory: the password never reaches a disk.
set -eu
umask 077

if [ -z "${SMTP_HOST:-}" ]; then
    # Default: the local test inbox
    host=mailpit:1025 from=alerts@example.com to=you@example.com
    username='' password='' require_tls=false
else
    host=$SMTP_HOST
    from=${ALERT_EMAIL_FROM:?set it in .env when SMTP_HOST is set}
    to=${ALERT_EMAIL_TO:?set it in .env when SMTP_HOST is set}
    username=${SMTP_USERNAME:-} password=${SMTP_PASSWORD:-}
    # Never send a real password without encryption
    require_tls=true
fi

# Makes a value safe inside single quotes in YAML and in the sed commands below
escape() { printf '%s' "$1" | sed "s/'/''/g; s/[&|\\\\]/\\\\&/g"; }

printf '%s' "$password" > /tmp/smtp_password
sed -e "s|@HOST@|$(escape "$host")|" \
    -e "s|@FROM@|$(escape "$from")|" \
    -e "s|@TO@|$(escape "$to")|" \
    -e "s|@USERNAME@|$(escape "$username")|" \
    -e "s|@REQUIRE_TLS@|$require_tls|" \
    /etc/alertmanager/alertmanager.yml.template > /tmp/alertmanager.yml
unset SMTP_PASSWORD password

# An empty cluster address turns off clustering, which one instance does not need
exec /bin/alertmanager --config.file=/tmp/alertmanager.yml \
    --storage.path=/alertmanager --cluster.listen-address=
