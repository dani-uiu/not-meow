# The groups server

A Cloudflare Worker with a D1 database, on the free plan. It keeps only what the
Friends screen shows: a name each person chooses, their cat and accessory, their
streak, their focus minutes per week and their weekly bets. No tasks, no apps,
no e-mail. `DELETE /v1/members/me` forgets a person completely.

## Put it online (once)

From this folder, with Node installed:

```sh
npx wrangler login
npx wrangler d1 create notmeow-grupos          # copy the database_id into wrangler.toml
npx wrangler d1 execute notmeow-grupos --remote --file schema.sql
npx wrangler deploy
```

Then, in the Cloudflare dashboard, give the Worker the address the app uses
(`grupos.daniui.dev`, see `GROUPS_API` in src/groups.h) under Settings > Domains & Routes.

## Try it on your computer

```sh
node server/test.mjs                  # its own checks
node server/dev.mjs 8787              # a local server; then open the app with
NOTMEOW_GROUPS=http://127.0.0.1:8787  # this so it uses it
```
