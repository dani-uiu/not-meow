# Not Meow

A cat that lies down on the apps you shouldn't be opening yet.

You write down what you have to do today (or bring it in from Canvas or your calendar), pick the apps that pull you away, and while something is still pending, the cat sits on top of them. When you finish, he gets up and leaves.

[Leer en español](README.es.md)

The cat covers what is inside the window but leaves the title bar free: you can still move it, resize it, minimize it or close it whenever you want.

## How you get your apps back

Each task says how it counts as done:

- **Timer**: you worked on it for the minutes you chose.
- **File**: a file you picked was saved after you made the task.
- **Canvas**: the assignment shows as submitted in Canvas.
- **Commit**: a new commit appears in a repository you picked.
- **Witness**: someone you trust gives you the 6-digit code from their phone. If they don't answer in time, the task frees itself.

There is an emergency exit too. It asks you to wait a minute, then the cat takes an hour off and your streak starts over.

## When the cat covers

Having something due in two days doesn't mean you'll do it now, so you choose when each task starts counting:

- **At a time**: "I'll do it Tuesday at 5". The cat lies down from then until you finish it.
- **In a work block**: a stretch of time with several tasks in it, like weekdays from 4 to 7, in turns of 50 minutes with 10-minute breaks. The cat covers in the work turns and leaves you alone in the breaks. A block works even outside office hours, since you chose it.
- **Not planned**: a delivery only counts in its last 12 hours (you can change that in Settings). A focus block counts all of its day.

**Repeating tasks.** When you make a task you can have it repeat and pick the days of the week. On each of those days an ordinary task appears; days you did not open the app leave nothing late behind. If the due time has already passed when you open it, or the minutes no longer fit before midnight, that day is skipped. A delivery you did not do stays late until the next one arrives, and then it counts as not done. To stop one, go to Settings: the task already on your list stays.

Once a task is counting, you can't move it to later.

About 5 minutes before the cat comes you get a notification, so you can save your game or your message. In Settings you can make it 10 minutes or turn it off. At the end of a break it tells you 1 minute before.

## Weekly summary

On the home screen, press **Week** (or your streak) to see your focus for each day, what got done and what did not, the croquetas you earned from tasks and turns, and how it compares with the week before. You can look up to 8 weeks back. This summary stays on your computer.

## Cats

There are nine to choose from: Misifus, Tiki, Dami, Higgs, Molly, Felix, Pulga, Pan-Pan and Biscuit. Change yours in Settings whenever you like.

There is a secret character, Luna, who shows up if you type the Konami code with the Not Meow window open (↑ ↑ ↓ ↓ ← → ← → B A).

## Download

Windows and Mac builds are on the Releases page. The app is light and runs from the tray (Windows) or the menu bar (Mac).

On a Mac the app is not signed by Apple, so the first time you open it, right-click it and choose Open.

New versions install by themselves: once a day the app asks GitHub whether there is a newer release, checks that the download is exactly the file published there, and swaps itself for it when the cat is not lying down and the window is closed. In Settings you can choose to only be told. On a Mac, move the app to Applications first so it can replace itself.

## Browser extension

The cat can also lie down on websites in Chrome, Edge and Brave (Firefox comes later). The extension asks the Not Meow app on your computer whether the cat is lying down, so the app has to be open, and when it is closed the extension never covers anything.

1. Download `not-meow-chrome.zip` from the release and unzip it somewhere it can stay.
2. Open `chrome://extensions`, turn on **Developer mode** and press **Load unpacked**.
3. Pick the `not-meow-chrome` folder.
4. Open Not Meow once, so it tells the browser where it is.
5. Press the extension's icon and add the websites the cat should cover.

While the cat is lying down you can add websites but not remove them. Settings in the app shows when the extension is connected.

## Canvas and calendar

- **Canvas**: in Canvas, open Account > Settings > New access token, and paste the token and your school's Canvas address in Not Meow's settings. Not Meow only reads your assignments and whether you submitted them.
- **Calendar**: paste your calendar's private iCal address in settings to pick events and turn them into tasks.

## Building it yourself

- Windows: `build.bat` with MinGW-w64 gcc.
- Mac: `./build-mac.sh` with the Xcode command line tools.
- Checks on Linux: `make test` and `make selftest`.

## License

Source-available, not open source: you can read the code, build it and change it for yourself, but not share or sell copies. The full terms are in [LICENSE](LICENSE). Versions up to 0.4.0 were published under MIT and keep it.

The pixel font comes from Tomcoonery, and the QR code library is Project Nayuki's (MIT).
