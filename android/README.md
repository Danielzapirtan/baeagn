# Lichess Bot Timer

Small native Android app that dispatches `Danielzapirtan/baeagn`'s
`lichess-bot.yml` workflow on `main` every 150 minutes. In the app, enter a
GitHub personal access token with **Actions: read and write** permission and
start the schedule. The token is encrypted with Android Keystore. On Android
12+, grant the app's **Alarms & reminders** exact-alarm access when prompted.
The schedule is restored after reboot; dispatch results appear when reopening
the app.

Open this directory in Android Studio and run the `app` configuration.
