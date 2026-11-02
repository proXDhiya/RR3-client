# Events

Real Racing 3 ships its timed events with fixed dates: championship rounds, special events (limited
time series with a car to win) and weekly time trials. When an event's last day has passed, the game
shows it as ended, and EA's servers used to add new ones. Those servers are closed, so the **Events**
page lets you run any of them again, or plan one for a later date.

The game's own files are not changed. The launcher writes a copy of the game's event data with the new
dates, and the game reads that copy instead. **Original dates** puts a round back the way it was.

## Seasons and rounds

The page has three tabs: **Championships**, **Special events** and **Time trials**. On the
Championships tab, pick a season in the box next to the tabs (the newest is shown first). Each round
shows its dates and a status.

The filter next to it narrows the list: **All**, **Running or coming**, or **Rescheduled** (the ones
whose dates you changed).

| Status | Meaning |
|---|---|
| **Active** | The round is running. The game shows how long is left. |
| **Upcoming** | The round starts later. |
| **Ended** | The round is over. The game shows *Round ended*. In the game's **Change Round** screen it stays open: events of a car you own can still be raced. |
| **Rescheduled** | You changed the dates of this round. |

## Special events and weekly time trials

The **Special events** tab lists the limited time series that have a car to win, and the **Time
trials** tab lists the weekly time trial competitions, newest first. Each shows the championship round
it belonged to. There are hundreds, back to 2016: type a part of the name in **Search by name** to find
one.

Run them again exactly like a round. A special event or a time trial runs 7 days unless you choose
otherwise. A weekly time trial that is running appears on the home screen and in the game's time trial
menu, with the time left.

The game shows a special event only in the hub of its championship round, and lends its car only while
that round is running. So running a special event also runs its round, at least 14 days: press **Enter
round** on the game's home screen and find the event there. A round planned over another one's dates
replaces it.

Every round after the current one also runs while the current round does, so its special events are
ready to start when you pick it in the game's **Change Round** screen. The game still opens on the
current round. To keep only the current round live, set `"later_rounds_live": false` in
`etc/events.json`.

Special events and time trial competitions from before 2021 belong to no round. When you run one, the
launcher adds it as a card to the hub of the round in progress, with its own car and sponsor pictures where the game still has them: press
**Enter round** and find it there. The game also offers some of them in a window when it starts.

## Pictures of old events

The game no longer has the pictures of many events from before 2021. The launcher uses the game's own
pictures of the same car where it can. For the rest it can download free photos from Wikimedia Commons:

```
PYTHONPATH=lib .venv/bin/python -m rr3.eventpics fetch
```

They are kept in `var/lib/eventart`, one folder per event, with `source.json` naming the page, the
licence and the author of each photo. The game uses them the next time it starts. Run `retry` instead of
`fetch` to try again the ones that failed.

A weekly time trial you run takes the place of this week's automatic one for as long as it lasts: the game
shows one weekly time trial at a time.

## Run an event again

1. Press **Run again** on an event, or **Change** on one that is running.
2. Choose **Start now**, or **On a date** and enter the day, for example 2026-12-24.
3. Enter how many days it runs, from 1 to 365.
4. Press **Schedule**. The line under the buttons shows when it will end.

The change applies the next time the game starts. Close the game first if it is running.

> **Tip** Plan a round for a family race night: choose **On a date**, and everyone who plays on this PC
> finds it open on that day.

| Button | What it does |
|---|---|
| **Original dates** | This event back to the dates in the game's data |
| **Restore all dates** | Every event back to its own dates |

## Good to know

- Dates follow the game clock. If **Server** sets the clock to another date, the statuses here follow it.
- Progress you made in an event stays when it runs again.
- Rounds that were never released are not in the game's data, so they cannot be added. The game shows
  *Please update to the latest version* for those.
- The settings are saved in `etc/events.json`, and the copy of the event data in `var/lib/overlay/`.
