#!/bin/sh
# Starts the C64 lab's parlor: a container named c64-parlor on the Docker network c64lab, which has no way
# out (--internal), with parlord on port 16501 (on the lab network; an empty database), the bot, and the lab's orchestrator
# (test/lab/orch.py) answering the runner's `need` steps through test/work/c64xchg. ParlorNet comes from a
# checkout (PARLORNET), mounted read-only; MOTD=file sets the message of the day (a path in the checkout).
# The bot moves at once; THINK=least,most makes it wait that many seconds first (the deployed bot: 0.5,2).
# The container runs unprivileged, with every capability dropped.
# TERMS=file is a terms page (such as test/lab/site/terms.htm), which turns on the agreement question for a
# new account (the parlor's web extension serves it too, as a real parlor's does), and SETTINGS=file the parlor's settings (test/lab/site/age13.conf asks for age 13 or older,
# preset.conf limits chat to the set phrases). The parlor gets copies of them in its state folder. LABNET and
# LABNAME name another network and container, for a second lab beside the first (run.sh takes the same two).
set -eu
: "${PARLORNET:?set PARLORNET to a ParlorNet checkout}"
LAB=$(cd "$(dirname "$0")/../lab" && pwd)
WORK=$(cd "$(dirname "$0")/.." && pwd)/work
LABNET=${LABNET:-c64lab}
LABNAME=${LABNAME:-c64-parlor}
mkdir -p "$WORK/c64srv" "$WORK/c64xchg"
SITEARGS=
WEBKEY=
WEB=
if [ -n "${TERMS:-}" ]; then
	mkdir -p "$WORK/c64srv/site/pages"
	cp "$TERMS" "$WORK/c64srv/site/pages/terms.htm"
	SITEARGS="--terms /srv/site/pages/terms.htm"
	WEBKEY="python3 -m parlord.frontends --keys /srv/keys add web > /dev/null 2>&1;"
	WEB="PARLOR_SITE=/srv/site python3 -m adapters.web --port 8080 --core 127.0.0.1:16590 --key /srv/keys/web.key > /srv/web.log 2>&1 &"
fi
if [ -n "${MOTDFILE:-}" ]; then
	cp "$MOTDFILE" "$WORK/c64srv/motd.txt"
	SITEARGS="$SITEARGS --motd /srv/motd.txt"
fi
if [ -n "${SETTINGS:-}" ]; then
	cp "$SETTINGS" "$WORK/c64srv/settings.conf"
	SITEARGS="$SITEARGS --settings-file /srv/settings.conf"
fi
rm -f "$WORK/c64srv/lab.db" "$WORK/c64srv/lab.db-wal" "$WORK/c64srv/lab.db-shm" "$WORK/c64xchg/need" "$WORK/c64xchg/steps.txt"
docker network inspect "$LABNET" >/dev/null 2>&1 || docker network create --internal "$LABNET" >/dev/null
docker rm -f "$LABNAME" >/dev/null 2>&1 || true
docker run -d --name "$LABNAME" --network "$LABNET" --cap-drop ALL --security-opt no-new-privileges \
	-u "$(id -u):$(id -g)" -e HOME=/tmp -e PYTHONDONTWRITEBYTECODE=1 \
	-v "$PARLORNET:/pn:ro" -v "$LAB:/lab:ro" -v "$WORK/c64srv:/srv" -v "$WORK/c64xchg:/xchg" \
	python:3.13-slim sh -c "cd /pn && python3 -m parlord.frontends --keys /srv/keys add bot > /dev/null 2>&1; $WEBKEY
	  python3 -m parlord --host 0.0.0.0 --port 16501 --name labparlor --auth password --signup password --frontend-port 16590 \
	    --keys /srv/keys --db /srv/lab.db --admin-telnet 0 --rate 1000 --burst 1000 ${MOTD:+--motd /pn/$MOTD} $SITEARGS \
	    > /srv/core.log 2>&1 &
	  sleep 2
	  $WEB
	  python3 -m bot --core 127.0.0.1:16590 --key /srv/keys/bot.key --think ${THINK:-0,0} --pace 0 --poll 0.3 > /srv/bot.log 2>&1 &
	  python3 /lab/orch.py /xchg > /srv/orch.log 2>&1 &
	  wait" >/dev/null
sleep 4
echo "$LABNAME on $LABNET: parlord on 16501"
