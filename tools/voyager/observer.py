"""Read-only instruments for the running Novice campaign, independent of watch_city."""
import json
import math
import os
import re
import time
from pathlib import Path

from oa_play import Harness, HarnessError, parse_craft_flags

# Campaign folder for saves and logs. Defaults to this folder, as when copied into a run.
RUN = Path(os.environ.get('VOYAGER_RUN') or Path(__file__).parent).resolve()
# Harness port of the game this campaign drives (--Framework.Harness.Port).
PORT = int(os.environ.get('VOYAGER_PORT') or 18101)


class Guarded(Harness):
    """Harness that sends only one-line commands `approved` accepts, refusing the rest unsent."""

    def __init__(self, approved, **kwargs):
        super().__init__(**kwargs)
        self.approved = approved

    def send(self, line):
        words = line.split()
        if not words or line != ' '.join(words) or not self.approved(words):
            raise HarnessError(f'not approved: {line!r}')
        return super().send(line)


def read_only(words):
    return (words == ['status'] or len(words) == 2 and words[0] == 'gs'
            or len(words) == 3 and words[0] == 'control' and words[2] == 'get')


def labs(detail):
    result = {}
    for lab in detail.split('|'):
        match = re.search(r'skill=(\d+):.*:([^:]+)\((\d+)/(\d+)\)$', lab)
        if match:
            skill, topic, done, cost = match.groups()
            left = max(0, int(cost) - int(done))
            result[topic] = {'progress': int(done), 'cost': int(cost),
                             'hourly_updates_left': math.ceil(left / int(skill)) if int(skill) else None}
    return result


def visible(h, stage):
    if stage == 'NotificationScreen':
        return {'notice': h.send('control TEXT_NOTIFICATION get').partition('text=')[2]}
    if stage == 'AlertScreen':
        # The map centres on the alerted building, so a player knows which one it is. The harness
        # line also carries its hidden alien count (crew=N), which a player cannot see: keep the name.
        match = re.search(r'\bdetail=alert_building=([^\s=]+)_crew=\d+(?:_|$)', h.status().raw)
        return {'alert_building': match.group(1) if match and match.group(1) != '-' else 'none'}
    if stage == 'BattleView':
        positions = h.gs('battle_positions')
        return {'squad': positions.get('mine_at'), 'spotted': positions.get('foe_at')}
    if stage != 'CityView':
        return {}
    funds = h.gs('funds')
    team = h.gs('agents')
    fleet = parse_craft_flags(h.gs('interceptors')['detail'])
    research = h.gs('research')
    return {
        'balance': int(funds['balance']), 'income': int(funds['income']),
        'score': int(funds['score_total']), 'tactical': int(funds['tactical']),
        'damage_score': int(funds['city_damage']), 'incidents_score': int(funds['incidents']),
        'funding_cut': funds['funding_terminated'] == '1',
        'soldiers': int(team['soldiers']), 'fit': int(team['soldiers_fit']),
        'at_base_including_docked': int(team['soldiers_at_base']),
        'transport': {name: {'aboard': int(v['crew']), 'at': v.get('at'), 'home': v['home'] == '1'}
                      for _, name, v in fleet if int(v['crew'])},
        'projects': labs(research['labs_detail']), 'topics_available': int(research['startable']),
        'ufos_on_screen': h.screen_craft('ufos_screen'),
    }


def monitor(read, folder):
    h = Guarded(read_only, port=PORT, timeout=4)
    previous = None
    last_write = 0
    last_tick = None
    last_city = None
    failures = 0
    changed = time.monotonic()
    while True:
        try:
            stage = h.status().stage
            clock = h.gs('time')
            state = {'stage': stage, **read(h, stage)}
            if h.status().stage != stage:
                continue
            failures = 0
        except (HarnessError, TimeoutError) as error:
            print(time.ctime(), error, flush=True)
            failures += 1
            if failures >= 10:
                raise
            time.sleep(3)
            continue
        now = time.monotonic()
        if clock['ticks'] != last_tick:
            last_tick, changed = clock['ticks'], now
        state['city_clock_stationary'] = stage == 'CityView' and now - changed > 10
        if state != previous or now - last_write >= 60:
            record = {'observed': time.time(), **clock, **state}
            if 'tactical' in state:
                if last_city:
                    record['change_since_city_sample'] = {
                        k: state[k] - last_city[k] for k in ('score', 'tactical', 'balance', 'fit', 'soldiers')
                        if state[k] != last_city[k]
                    }
                last_city = state
            line = json.dumps(record, sort_keys=True) + '\n'
            with (folder / 'events.jsonl').open('a') as stream:
                stream.write(line)
            temp = folder / 'latest.tmp'
            temp.write_text(line)
            temp.replace(folder / 'latest.json')
            previous, last_write = state, now
        time.sleep(1 if stage == 'BattleView' or state.get('ufos_on_screen') else 3)


if __name__ == '__main__':
    os.umask(0o077)
    folder = RUN / 'strategy'
    folder.mkdir(exist_ok=True)
    monitor(visible, folder)
