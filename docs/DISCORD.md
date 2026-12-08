# Discord sign-in

The launcher signs in with Discord so your display name becomes your in-game
name. It uses the **authorization code flow with PKCE**, runs as a *public*
client (no client secret anywhere), opens your normal browser and listens on a
loopback port for the callback. Tokens are stored encrypted with DPAPI in
`%APPDATA%\project-fuse-launcher\session.bin`.

You need your own Discord application — that is a two-minute job.

## 1. Create the application

1. <https://discord.com/developers/applications> → **New Application**
2. Name it anything (`Project Fuse` works).

## 2. Configure OAuth2

Sidebar → **OAuth2**:

- turn **PUBLIC CLIENT** on — this is what makes PKCE work without a secret
- **Redirects** → *Add Redirect*:
  ```
  http://127.0.0.1:53682/callback
  ```
  It must match exactly, including `127.0.0.1` rather than `localhost` and the
  trailing `/callback`.
- copy the **Client ID** (Application ID).

## 3. Give it to the launcher

Launcher → **Settings** → *Discord application* → paste the Client ID → **Save**.

Or before launching:

```
set FUSE_DISCORD_CLIENT_ID=123456789012345678
```

Nothing else is needed — no bot token, no secret, no invite URL. The `identify`
scope is all the launcher asks for.

## Changing the port

If 53682 is taken, change it in Settings *and* add the matching redirect URI to
your Discord app:

```
http://127.0.0.1:53683/callback
```

## Errors

| message | cause |
| --- | --- |
| `invalid_client` | PUBLIC CLIENT is off, or the client ID is wrong |
| `invalid_grant` | redirect URI does not match exactly (port or path) |
| `invalid_request` | PKCE challenge missing — reinstall; the build is broken |
| `port already in use` | something else listens on 53682; change the port |
| browser opens, nothing happens | the callback never reached the launcher: a firewall blocking loopback, or the redirect was added as `localhost` |

The button stays on "Waiting for Discord…" until the callback arrives; press
Cancel to abort.
