# The groups server

A Cloudflare Worker with a D1 database, on the free plan. It keeps only what the
Friends screen shows: a name each person chooses, their cat and accessory, their
streak, their focus minutes per week and their weekly bets. No tasks, no apps,
no e-mail. `DELETE /v1/members/me` forgets a person completely.

A week takes late focus minutes until 24 hours after it ended in every time zone
(Tuesday 14:00 UTC). Only from that instant on can its bets be collected, and
`POST /v1/hours` for it answers 400 `closed`, so everyone collects from the same numbers.

## Put it online (once)

From this folder, with Node installed:

```sh
npx wrangler login
npx wrangler d1 create notmeow-grupos          # copy the database_id into wrangler.toml
npx wrangler d1 execute notmeow-grupos --remote --file schema.sql
npx wrangler deploy
```

The app talks to `https://notmeow.daniui.dev/api` (`GROUPS_API` in src/groups.h).
`wrangler deploy` sends that route to this Worker on its own (`routes` in wrangler.toml);
the rest of `notmeow.daniui.dev` stays with the landing page, a separate Worker, so
publishing one never touches the other. The route only answers once
`notmeow.daniui.dev` exists in Cloudflare's DNS with the orange cloud on, which the
landing page's custom domain does. To check it: `https://notmeow.daniui.dev/api/v1`
should answer `{"ok":true,"name":"Not Meow groups"}`.

## Try it on your computer

```sh
node server/test.mjs                  # its own checks
node server/dev.mjs 8787              # a local server; then open the app with
NOTMEOW_GROUPS=http://127.0.0.1:8787  # this so it uses it
```
