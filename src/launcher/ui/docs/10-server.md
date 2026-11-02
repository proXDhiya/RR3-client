# Server

Real Racing 3 talks to EA's online servers for its clock, daily rewards, offers and events. Those
servers are closed. The launcher has a **built-in server** that answers the game instead, on this PC.
Nothing is sent anywhere.

The **Server** page sets what it answers. The settings are saved in `etc/server.json` and apply the
**next time the game starts**. Like **Settings**, changes stay a draft until you press **Save changes**
or Ctrl+S.

## Connection

| Setting | What it does |
|---|---|
| **Built-in server** | The server inside this launcher. Always used for now. |
| **Hosted server** | A server on the internet, shared with other players. Not available yet, so it is greyed out. Multiplayer does not need it (see *Multiplayer*). |
| **Play offline** | The server does not answer at all, as if this PC had no connection. The game then has no shared clock, so daily rewards and timed events wait. |

## Game clock

The game asks the server for the time. Daily races, daily rewards, limited time series and
championships all follow that clock.

| Clock | What the game sees |
|---|---|
| **Real time** | Today, now. |
| **From a date** | The day you enter (year-month-day, for example 2026-06-02), at the current time of day. The clock then runs normally. |
| **Shifted** | Today plus a number of days, or minus with a minus sign. |

**The game will see** shows the date and time the game will get with the settings on the page.

> **Tip** Going back to a date the game's data knows can bring back events from that time. Your
> progress is not changed by the clock. Timers that are already running in the game, such as car
> deliveries and upgrades, follow the clock too.

To check what the game used, open **Logs** and search the game log for *server time*.

## Free help

The game offers help in exchange for watching a short video: a crew member for the next race,
shorter waits for deliveries, servicing and upgrades, and extra drive points. The videos came from ad
networks that cannot be reached any more, so the buttons did nothing.

With **Video offers** on, the built-in server gives the reward at once, without a video.

| Setting | What it does |
|---|---|
| **Video offers** | On: the rewards are given at once. Off: no video is ever available, as with no connection. |
| **Crew hires per day** | How many crew members you can hire this way each day. |
| **Drive points per day** | How many times a day you can get drive points this way. |

## The crew

Before a race, the **CREW** column on the right of the car screen holds three people. Tap one to
hire them for the next race.

| Crew member | Bonus for the next race |
|---|---|
| **Manager** | Double R$ if you win |
| **Agent** | Double fame |
| **Crew Chief** | No damage to repair after the race |

New careers unlock the Agent and the Crew Chief as your driver level goes up. A card that says
*Increase your Player Level* is not available yet.

> **Note** The crew needs the file `crew.bin` from the game data. Imports since this version keep it.
> If **HIRE NOW** does nothing, import your game data again from **Settings**. See *Game data*.

## Multiplayer

The game's **Online Multiplayer** works again, with a multiplayer server that comes with the launcher.
Race other players on this PC or on the other PCs of your home network. Up to 8 players race together.

| This PC | What it does |
|---|---|
| **Host** | This PC runs the multiplayer server and races on it. It starts by itself with the game and keeps running after the game closes, so the others can keep racing. The default. |
| **Join another PC** | Races on the server of another PC. Enter the address that PC shows. |
| **Off** | No online multiplayer. The game says it cannot connect. |

### Play with your family

1. Pick one PC to host. On its **Server** page, **Multiplayer** shows **Others join with**, for example
   *192.168.1.12*. Use the address marked **WI-FI** or **CABLE**, not **VPN**.
2. On every other PC, open **Server**, choose **Join another PC**, enter that address and save.
3. Start the game on each PC. Tap the first icon of the bar at the bottom of the home screen (two
   people), then **Enter now** and **Race now**.
4. Choose a car and press **GO**. When a second player arrives in the lobby, a 10 second countdown
   starts. Everyone who presses **GO** before it ends races together. Later players start the next
   race.

The tournament of the week offers three cars. If you do not own one, the game lends you one for
the race.

> **Note** The game talks to the host on UDP ports 60000 and 60001, also during the race: the host
> passes each player's moves to the others. A firewall on the host must let these ports through.

### Bots

A race needs at least two drivers. A player who waits alone in the lobby for 5 seconds gets bots, so
there is always someone to race. Choose how many on the host, under **Bots** (off, 1, 3 or 7).

The bots come from a roster of 100 drivers. Each has a name, a country, a racing number and a rating,
and their picture is their country's flag, as the game showed players without a picture. They are made
up people. A bot takes its favourite of the cars
the week allows, so the grid mixes the event's cars.

Bots are picked near the rating of the people in the room, so the higher you climb, the faster they
drive. **Bot level** moves them below or above you:

| Level | Bots near |
|---|---|
| **Easy** | 300 below your rating |
| **Medium** | 100 below |
| **Hard** | 75 above (the default) |
| **Pro** | 300 above |

They drive the racing line of the game's own computer drivers, braking for each corner and keeping to
the road. Their pace comes from their rating. Once the host has seen people race a track, it measures
against the best lap on it, so the bots match the cars and the tracks the family really races. A
recorded race of the family on the track (`var/lib/mprecord`) can replace a bot's drive when it has the
same pace.

Bots drive like people. They react to the lights and accelerate off the grid, have a good or a bad day,
are slower on the first lap and make mistakes: a lock-up or a wide moment costs them a second or two,
and now and then one spins. Rookies and aggressive drivers make more of them, consistent ones fewer.

### Ratings

Every race changes the people's ratings: winning against higher rated drivers gives more. The host
keeps everyone's rating in `var/lib/mpstats.json`, so the whole family shares one ranking. The bots keep
their ratings: they are the ladder. The **Leaderboard** tab of the online event shows it, with everyone's
picture. The week and the tracks follow the host's **Game clock**.

### Racing

Each week has three different road courses, the same on every PC. The track changes every 5 minutes.
One to three laps, depending on the length of the track: a race lasts about two to three minutes. Driving into walls or other cars gives a speed
penalty, and staying still for about 15 seconds disqualifies you, as in the original game.

When every person has crossed the line, the bots still racing finish at once, with the time they were on
course for. The results show everyone's time, picture and rating change. The host checks each finish
against its own clock and the laps it saw: a finish it does not believe counts as a DNF.

Quitting a race from the pause menu counts as a DNF and costs rating. Your result shows at once, you do
not wait for the others. People who quit are placed by when they left: the first to quit is last and
loses the most, the next one loses less. When everybody else has quit, the driver who stayed wins the
race on the spot. Closing the game in the middle of a race counts as quitting.

The server's activity is in `var/log/mpserver.log`. To stop it, close it from the system monitor or
restart the PC. It starts again with the next game on a hosting PC.

## Weekly time trial

Every Monday (00:00 UTC on the game clock) a new weekly time trial starts: the next of the 303 the game
came with, moved to this week. It is on the stopwatch button of the home screen, with the time left,
the reward tiers (Rookie to Legend) and its leaderboard. Set a lap: your best time goes to the host and
counts on everyone's board, next to the times of the roster's 100 drivers.

Your lap's ghost goes to the host too. On the board, tap a driver to race their ghost or watch their
lap. A person's ghost is the lap they drove. A roster driver races a person's lap on the same event (or
the same track) slowed or sped up to the driver's time on the board, so they have no ghost until
somebody on the host has driven there.

To stop the weekly change, set `"auto_weekly": false` in `etc/events.json`. Events you start again
yourself on the Events page still count.

## Championship rounds

When the last championship round of the game had ended, the game asked for an update. Now every four
weeks the next of the game's 36 regular rounds (2021 to 2025, in order) runs again, from Monday 00:00
UTC. Rounds you start yourself on the **Events** page take its place. To stop it, set
`"auto_rounds": false` in `etc/events.json`.

## Sales

The shop has sales again, the same on every PC. Every week three cars cost 20 to 40% less (a green %
on their maker in the dealership, "Special opportunity" on the car) and upgrades cost 30% less for a
dozen cars (Garage, Special offers). From Friday to Sunday servicing costs half for every car. To turn
the sales off, set `"auto_sales": false` in `etc/server.json`.

## Achievements

The server keeps each driver's achievements (var/lib/achievements). The game reports a new one once and
the server confirms the whole list, so an achievement you already claimed no longer pops up again after
a restart.

## Leaderboards

The game's leaderboards come from the multiplayer host, so everyone playing on it shares them:

| Board | Where | What |
|---|---|---|
| Online ratings | Multiplayer, **Leaderboard** tab | The ratings of the people and of the roster |
| Weekly time trial | Stopwatch, the time trial's page | Best lap times |

Every finished race is sent to the host, which keeps each person's best time per event. A time that is
not possible (far quicker than the track allows) is rejected, and the game says so.

## Friends

The other people who race on the host are the game's friends. Their pictures show on the career event
cards they raced ("Friends to beat"), and when you start such an event they race you as Time Shifted
Multiplayer drivers: their car, driven by the game to match their best time. The TSM leaderboard on the
home screen (the podium button) compares your career with theirs: cars owned, level, time played,
distance and more. A friend's numbers come from the last time they played.

When a friend on the host sets a better time than yours on a career event you have raced, the game's
mailbox tells you ("NAME beat you ...") with a button to go and race it again. The game checks for this
news when it starts and every 15 minutes.

## Gifts

On the host PC the launcher's Server page has a **Gifts** section: choose a player, type the gold, R$
or M$ and a message, and press **Give**. The player gets it with a popup at their next game start,
once. The list under it shows the last gifts and whether they were collected.

The same from a terminal, also for other rewards:

    .venv/bin/python -m rr3.services.mpserver --gift PLAYER_ID "type:wrench,qty:100;type:money,qty:5000" "A gift" "Have fun"

`wrench` is gold, `money` is R$, `mdollars` is M$. The player id is the driver id of the career (the
Careers page shows it). Gifts are kept in `var/lib/gifts.json`.

## Race Teams

Teams live on the multiplayer host too: create or join one, see the members with their levels, post on
the team wall. Every Monday a new team challenge starts, one of the game's own online multiplayer goals
(laps or distance, any car, any track). Your online races add to your team's score, and the four best
teams of the week share the gold prizes shown on the team page. The team leaderboard (the 1 2 3 tab)
ranks your teams against a dozen roster teams whose scores grow through the week.

## Online features

The Server page lists what the host gives the games: the weekly time trial, leaderboards, Race Teams,
friends, shop sales and achievements. New time limited events with stages are not there yet: they show
greyed out (past ones can run again from the Events page).

## What the game is told

The game also reads settings from an online configuration. The table at the bottom of the Server
page shows each value the built-in server gives it, for example how many crew hires a day are allowed.
