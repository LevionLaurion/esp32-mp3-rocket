# Optional: web app on a small home server

The rocket already has its own web page. This adds a nicer, installable app with covers, figures, limits and statistics.
It runs on any always-on Linux box (NUC, Raspberry Pi). Plain Python 3, no packages needed.

```
phone  ->  home server (server/web.py)  ->  rocket (WiFi)
```

```
SPACEROCKET_ZIEL=http://<rocket-ip> python3 -m server.web
```

Then open `http://127.0.0.1:8778`. To start it automatically, use [`units/spacerocket-web.service`](units/spacerocket-web.service).
By default it only listens on the machine itself. For access from your phone, put a reverse proxy in your home network in front.

**There is no login. Never expose it to the internet.** The app is in German.
