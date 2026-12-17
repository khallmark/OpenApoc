"""Coach: compares what the sandboxed player saw and did with the privileged ground truth.

Reads the public observer's log (RUN/strategy/events.jsonl) and the privileged diagnostics log
(PRIVATE/events.jsonl) and writes findings to PRIVATE/coach/. It never connects to the game.
Each finding names the evidence, the signal a player could have seen, and a proposal for the
deterministic player. Findings are for people improving the player; they are never its input.

Run beside a campaign:  PYTHONPATH=tools:tools/voyager python3 tools/voyager/coach.py
Replay a finished run:  ... coach.py --once
"""
import json
import os
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from tempfile import NamedTemporaryFile

from diagnostics import PRIVATE, inside
from observer import RUN

HOUR = 144 * 3600              # game ticks
LINGER_HOURS = 6               # review persistent infestations, even after a battle
RUNWAY_WEEKS = 6               # 01-opening-economy-bases.md: keep six weeks of burn
SMALL_SQUAD = 4                # early incidents were won with four soldiers
RELATION_MARKS = (25, 0, -25, -40)   # funding is cut below -50


def crews(detail):
    """'B1:crew=3|B2:crew=1' -> {'B1': 3, 'B2': 1}. The engine lists the first 12 only."""
    out = {}
    for item in (detail or '-').split('|'):
        name, _, crew = item.partition(':crew=')
        if crew.isdigit():
            out[name] = int(crew)
    return out


def building_id(alert_name):
    """The AlertScreen names a building ('Eden_Mansions'); diagnostics use its id."""
    return 'BUILDING_' + alert_name.upper()


@dataclass
class Alert:
    building: str
    tick: int
    already_away: set
    aliens: int = 0
    aboard: int = 0
    arrival: int = 0


class Coach:
    def __init__(self):
        self.findings = []
        self.keys = set()
        self.infested = {}         # building id -> first tick seen infested
        self.crew = {}             # building id -> aliens, latest privileged sample
        self.sampled = False       # a privileged sample has arrived
        self.complete = False      # the crew list covers every infested building
        self.ufos = {}             # drop-capable alien craft in the latest checkpoint
        self.craft_counts = {}     # checkpoint context, not proof of a deployment
        self.pending = []          # alerts waiting for a human-city sample
        self.alert = None          # latest alert, including while pending
        self.away = set()          # craft away from base at the last city sample
        self.last_private = None   # tick of the latest privileged sample
        self.relation = None
        self.fit = self.home = 0
        self.checkpoint = None

    def add(self, rule, tick, key, text, evidence, signal=None, proposal=None):
        if (rule, key) in self.keys:
            return
        self.keys.add((rule, key))
        self.findings.append({'rule': rule, 'ticks': tick, 'day': tick // HOUR // 24 + 1,
                              'hour': tick // HOUR % 24, 'text': text, 'evidence': evidence,
                              'visible_signal': signal, 'proposal': proposal})

    def public(self, row):
        tick, stage = int(row['ticks']), row['stage']
        if stage == 'CityView':
            self.fit, self.home = row['fit'], row['at_base_including_docked']
            away = {name: v for name, v in row['transport'].items() if not v['home']}
            self.away = set(away)
            alert = self.alert
            if alert and 0 <= tick - alert.tick < 2 * HOUR:
                for name, v in away.items():
                    if name not in alert.already_away and v.get('at') == alert.building and v['aboard'] > alert.aboard:
                        alert.aboard, alert.arrival = v['aboard'], tick
                self.check_squad(alert)
        elif stage == 'AlertScreen' and row.get('alert_building', 'none') != 'none':
            b = building_id(row['alert_building'])
            if not self.alert or self.alert.building != b or tick - self.alert.tick >= HOUR:
                # The engine alerts only while aliens are inside (Building::detect), and the
                # privileged sample before the alert may predate the drop. Judge it at the next one.
                self.alert = Alert(b, tick, self.away)
                self.pending.append(self.alert)

    def check_squad(self, alert):
        if alert.aliens and alert.aboard > max(SMALL_SQUAD, 2 * alert.aliens):
            self.add('oversized_squad', alert.arrival, f'{alert.building}@{alert.tick}',
                     f'{alert.aboard} soldiers aboard at {alert.building}; '
                     f'{alert.aliens} aliens at the post-alert sample.',
                     {'aboard': alert.aboard, 'aliens': alert.aliens},
                     'Early incidents are small; the map centres on the alert building.',
                     f'Cap the incident squad at {SMALL_SQUAD} until incidents grow '
                     '(gene min_squad sets only the floor).')

    def judge(self, tick):
        due = [p for p in self.pending if p.tick <= tick]
        self.pending = [p for p in self.pending if p.tick > tick]
        for alert in due:
            b, t = alert.building, alert.tick
            aliens = self.crew.get(b)
            if aliens is None and self.complete:
                self.add('alert_unmatched', tick, f'{b}@{t}',
                         f'Alert for {b}, but it was not infested at the next sample.',
                         {'infested': sorted(self.crew)},
                         proposal='Check the building name mapping; or the aliens moved on.')
            elif aliens:
                self.add('real_alert', t, f'{b}@{t}', f'Alert for {b}: {aliens} aliens at the next sample.',
                         {'aliens': aliens, 'sample_tick': tick})
                alert.aliens = aliens
                self.check_squad(alert)

    def private(self, row):
        tick = int(row['ticks'])
        point = row.get('checkpoint') or {}
        if point.get('file') and point['file'] != self.checkpoint:
            self.checkpoint = point['file']
            self.ufos = {k: v for k, v in point.get('human_city_ufos', {}).items()
                         if v.get('deposit_capacity')}
            weeks = point.get('full_weeks_static')
            if weeks is not None and weeks < RUNWAY_WEEKS:
                self.add('runway', tick, f'week{tick // (7 * 24 * HOUR)}',
                         f'Cash covers {weeks} weeks of burn at current income.',
                         {k: point.get(k) for k in ('payroll', 'upkeep', 'weekly_net_at_current_income')},
                         'Balance and the weekly funding screen are visible.',
                         f'Hold purchases over $5,000 until {RUNWAY_WEEKS} weeks are covered.')
            if point.get('unreadable'):
                self.add('save_shape', tick, point['file'], 'Parts of the checkpoint could not be read.',
                         point['unreadable'])
        if row.get('city') != 'CITYMAP_HUMAN' or 'buildings' not in row:
            return
        now = crews(row.get('crew_first_12'))
        count = int(row['buildings'])
        if len(now) != min(count, 12) or not all(now.values()):
            return  # Incomplete telemetry cannot establish a clearance or judge an alert.
        # A new infestation can also be movement from another building.
        report = self.sampled and self.complete
        complete = count <= 12
        for b in sorted(now.keys() - self.infested.keys()):
            self.infested[b] = tick
            if not report:
                continue
            droppers = sorted({u['type'] for u in self.ufos.values()})
            for kind in droppers:
                self.craft_counts[kind] = self.craft_counts.get(kind, 0) + 1
            self.add('new_infestation', tick, f'{b}@{tick}', f'{b} newly observed with {now[b]} aliens.',
                     {'drop_capable_craft_at_last_checkpoint': droppers, 'checkpoint': self.checkpoint},
                     'A lowering tube or a building alert can identify a target.',
                     'Track the building under a visible deployment, not every building a UFO passes.')
        if complete:
            for b in self.infested.keys() - now.keys():
                del self.infested[b]
            if self.alert and self.alert.tick <= tick and self.alert.building not in now:
                self.alert = None
        self.crew, self.complete, self.sampled = now, complete, True
        self.last_private = tick
        self.judge(tick)
        for b, since in sorted(self.infested.items()):
            # BattleView does not identify a building. Only a clear sample ends this episode.
            if b in now and tick - since >= LINGER_HOURS * HOUR:
                self.add('lingering', tick, f'{b}@{since}',
                         f'{b} has {now[b]} aliens, first seen infested {(tick - since) // HOUR} '
                         f'hours ago; {self.home} soldiers at base, {self.fit} fit.',
                         {'aliens': now[b], 'since': since},
                         'Check for a building alert or a visible deployment.',
                         'Prioritize a small squad for confirmed targets still awaiting investigation.')
        relation = int(row['government_relation'])
        if self.relation is not None:
            for mark in RELATION_MARKS:
                if self.relation >= mark > relation:
                    self.add('relation', tick, f'{mark}@{tick}',
                             f'Government relation fell to {relation}, below {mark}; funding is '
                             'cut below -50.', {'from': self.relation, 'to': relation},
                             'The Organisations screen shows the relation band.',
                             'Decline alerts whose aliens have left and stop fire over '
                             'Government buildings.')
        self.relation = relation

    def report(self):
        counts = {}
        for f in self.findings:
            counts[f['rule']] = counts.get(f['rule'], 0) + 1
        lines = ['# Coach report', '', f'Findings by rule: {json.dumps(counts, sort_keys=True)}', '',
                 f'Alerts awaiting a privileged sample: {len(self.pending)}; latest sample at tick '
                 f'{self.last_private}', '',
                 '## Craft at last checkpoint before new sightings (not confirmed drops)', '']
        lines += [f'- {k}: {v}' for k, v in sorted(self.craft_counts.items(), key=lambda x: -x[1])] or ['- none yet']
        lines += ['', '## Infested now', '']
        lines += [f'- {b}: {self.crew[b]} aliens since tick {t}' for b, t in self.infested.items()
                  if b in self.crew] \
            or ['- none']
        lines += ['', '## Latest findings', '']
        lines += [f"- day {f['day']} {f['hour']:02d}h {f['rule']}: {f['text']}"
                  for f in self.findings[-20:]] or ['- none yet']
        return '\n'.join(lines) + '\n'


class Follow:
    """Yields complete JSON lines appended to a file since the last call."""

    def __init__(self, path):
        self.path, self.offset = path, 0
        self.identity = None
        self.replaced = False

    def rows(self):
        if not self.path.exists():
            return []
        with self.path.open('rb') as f:
            stat = os.fstat(f.fileno())
            identity = stat.st_dev, stat.st_ino
            self.replaced = stat.st_size < self.offset or self.identity not in (None, identity)
            self.identity = identity
            f.seek(self.offset)
            data = f.read()
        end = data.rfind(b'\n') + 1
        self.offset += end
        rows = []
        for line in data[:end].splitlines():
            try:
                rows.append(json.loads(line))
            except ValueError:
                pass                   # a writer killed mid-line leaves a fragment; skip it
        return [r for r in rows if isinstance(r, dict) and isinstance(r.get('observed'), (float, int))
                and str(r.get('ticks')).isdecimal() and 'stage' in r]


class Replay:
    def __init__(self, public, private):
        self.sources = [Follow(public), Follow(private)]
        self.coach = Coach()
        self.last = None

    def step(self):
        rows = [(r['observed'], i, r) for i, source in enumerate(self.sources) for r in source.rows()]
        rows.sort(key=lambda row: row[:2])
        # A delayed writer can publish an older observation after the other log was read.
        if any(s.replaced for s in self.sources) or (rows and self.last and rows[0][:2] < self.last):
            self.__init__(*(s.path for s in self.sources))
            return self.step()
        for observed, i, row in rows:
            (self.coach.public if i == 0 else self.coach.private)(row)
            self.last = observed, i
        return len(rows)


def publish(path, text):
    # Replace the directory entry, never write through an existing link.
    with NamedTemporaryFile('w', dir=path.parent, delete=False) as out:
        out.write(text)
    os.replace(out.name, path)


def run(once=False):
    folder = PRIVATE / 'coach'
    if not RUN.is_dir() or inside(PRIVATE, RUN) or inside(RUN, PRIVATE) or folder.is_symlink():
        raise SystemExit(f'Need a campaign folder {RUN} with private telemetry {PRIVATE} outside it')
    folder.mkdir(mode=0o700, parents=True, exist_ok=True)
    replay = Replay(RUN / 'strategy' / 'events.jsonl', PRIVATE / 'events.jsonl')
    previous = None
    while True:
        replay.step()
        coach = replay.coach
        version = coach, len(coach.findings)
        if version != previous:
            publish(folder / 'findings.jsonl', ''.join(json.dumps(f, sort_keys=True) + '\n' for f in coach.findings))
            previous = version
        publish(folder / 'report.md', coach.report())
        if once:
            return coach
        time.sleep(5)


if __name__ == '__main__':
    os.umask(0o077)
    run(once='--once' in sys.argv[1:])
