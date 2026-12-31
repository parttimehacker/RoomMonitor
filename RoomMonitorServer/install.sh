#!/usr/bin/env bash
# Installs or updates RoomMonitorServer on a Raspberry Pi, using Apache.
# Run it from this folder as your normal user: bash install.sh
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")"
here=$(pwd)
python=${PYTHON:-/usr/bin/python3}    # Apache's Django module uses the system Python
www=/var/www/roommonitor

if [ "$(id -u)" -eq 0 ]; then
  echo "Run this as your normal user, without sudo. It asks for sudo when needed." >&2
  exit 1
fi
if [[ "$here" == *[[:space:]%\"]* ]]; then
  echo "Move this to a folder with no spaces, quotes or % in its path, then run it again." >&2
  exit 1
fi
if ! "$python" -c 'import sys; sys.exit(sys.version_info < (3, 10))'; then
  echo "This needs Python 3.10 or newer. This Pi has $("$python" --version)." >&2
  exit 1
fi

if ! dpkg -s apache2 libapache2-mod-wsgi-py3 python3-venv > /dev/null 2>&1; then
  sudo apt-get update
  sudo apt-get install -y apache2 libapache2-mod-wsgi-py3 python3-venv
fi

if [ ! -f .env ]; then
  name=$(hostname)
  hosts="${name,,}.local,${name,,},localhost,127.0.0.1"
  for address in $(hostname -I); do
    [[ "$address" == *:* ]] || hosts="$hosts,$address"
  done
  (
    umask 077
    cat > .env <<EOF
SECRET_KEY=$("$python" -c 'import secrets; print(secrets.token_urlsafe(50))')
ALLOWED_HOSTS=$hosts
MQTT_HOST=alpha.local
MQTT_PORT=1883
TIME_ZONE=America/Los_Angeles
STATIC_ROOT=$www/static
EOF
  )
  echo "Created .env with your settings."
fi

# Apache can't look inside a private home folder, so what it needs goes here.
sudo install -d -o "$(id -un)" -g "$(id -gn)" "$www"

[ -x venv/bin/pip ] || "$python" -m venv venv
venv/bin/pip install --quiet --disable-pip-version-check -r requirements.txt
venv/bin/python manage.py migrate --verbosity 0
venv/bin/python manage.py collectstatic --noinput --verbosity 0
echo "from server.wsgi import application" > "$www/app.wsgi"

sudo tee /etc/systemd/system/roommonitor-collector.service > /dev/null <<EOF
[Unit]
Description=Room Monitor MQTT collector
Wants=network-online.target
After=network-online.target

[Service]
User=$(id -un)
WorkingDirectory=$here
ExecStart=$here/venv/bin/python manage.py collect
Restart=always
RestartSec=5

[Install]
WantedBy=multi-user.target
EOF

# Django runs as your user, so it can share the database with the collector.
sudo tee /etc/apache2/sites-available/roommonitor.conf > /dev/null <<EOF
<VirtualHost *:80>
    ServerName $(hostname | tr '[:upper:]' '[:lower:]').local

    WSGIDaemonProcess roommonitor user=$(id -un) group=$(id -gn) threads=8 lang=C.UTF-8 locale=C.UTF-8 python-home=$here/venv python-path=$here
    WSGIProcessGroup roommonitor
    WSGIApplicationGroup %{GLOBAL}
    WSGIScriptAlias / $www/app.wsgi

    Alias /static/ $www/static/
    <Directory $www>
        Options -Indexes
        Require all granted
    </Directory>

    ErrorLog \${APACHE_LOG_DIR}/roommonitor-error.log
    CustomLog \${APACHE_LOG_DIR}/roommonitor-access.log combined
</VirtualHost>
EOF
sudo a2enmod --quiet wsgi
sudo a2dissite --quiet 000-default    # Apache's "It works!" page
sudo a2ensite --quiet roommonitor
sudo apache2ctl configtest

sudo systemctl daemon-reload
sudo systemctl enable --quiet apache2 roommonitor-collector
sudo systemctl restart apache2 roommonitor-collector
sleep 3
systemctl --no-pager --lines=0 status apache2 roommonitor-collector | grep -E '●|Active:' || true

echo
echo "Open http://$(hostname | tr '[:upper:]' '[:lower:]').local"
