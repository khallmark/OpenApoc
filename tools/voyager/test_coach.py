"""Coach rules on synthetic logs. Run: PYTHONPATH=tools:tools/voyager python3 -m unittest tools/voyager/test_coach.py"""
import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import coach
from coach import HOUR

NOON = 6220800  # day 1, 12:00


def city(tick, fit=10, home=10, transport=None, at=0.0):
    return {'observed': at or tick, 'ticks': str(tick), 'stage': 'CityView', 'fit': fit,
            'at_base_including_docked': home, 'transport': transport or {}}


def alert(tick, name):
    return {'observed': tick, 'ticks': str(tick), 'stage': 'AlertScreen', 'alert_building': name}


def truth(tick, crew, relation=60, listed=None):
    detail = '|'.join(f'{b}:crew={n}' for b, n in crew.items()) or '-'
    return {'observed': tick, 'ticks': str(tick), 'stage': 'CityView', 'checkpoint': {},
            'buildings': str(len(crew) if listed is None else listed), 'crew_first_12': detail,
            'government_relation': str(relation), 'city': 'CITYMAP_HUMAN'}


def rules(c):
    return [f['rule'] for f in c.findings]


class Rules(unittest.TestCase):
    def test_alert_judged_at_the_next_sample(self):
        # The drop lands between samples: the sample before the alert shows nothing yet.
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.public(alert(NOON + 60, 'Eden_Mansions'))
        self.assertEqual(rules(c), [])
        c.private(truth(NOON + 61, {'BUILDING_EDEN_MANSIONS': 2}))
        self.assertEqual(rules(c), ['new_infestation', 'real_alert'])
        self.assertEqual(c.findings[1]['evidence'], {'aliens': 2, 'sample_tick': NOON + 61})
        self.assertEqual((c.findings[0]['day'], c.findings[0]['hour']), (1, 12))

    def test_alert_without_ground_truth_is_not_judged(self):
        c = coach.Coach()
        c.public(alert(NOON, 'A'))
        self.assertEqual(rules(c), [])

    def test_alien_city_cannot_clear_or_judge_a_human_alert(self):
        c = coach.Coach()
        c.private(truth(NOON, {'BUILDING_A': 2}))
        c.public(alert(NOON + 1, 'A'))
        c.private({**truth(NOON + 2, {}), 'city': 'CITYMAP_ALIEN'})
        c.private(truth(NOON + 6 * HOUR, {'BUILDING_A': 1}))
        self.assertEqual(rules(c), ['real_alert', 'lingering'])
        self.assertEqual(c.infested['BUILDING_A'], NOON)

    def test_arrival_before_confirmation_keeps_its_original_tick(self):
        c = coach.Coach()
        c.public(city(NOON))
        c.public(alert(NOON + 1, 'A'))
        c.public(city(NOON + 2, transport={'V': {'home': False, 'aboard': 6, 'at': 'BUILDING_A'}}))
        c.public(city(NOON + 3))
        self.assertEqual(rules(c), [])
        c.private(truth(NOON + 4, {'BUILDING_A': 2}))
        self.assertEqual(rules(c), ['real_alert', 'oversized_squad'])
        self.assertEqual(c.findings[-1]['ticks'], NOON + 2)

    def test_unmatched_alert_only_on_a_complete_list(self):
        c = coach.Coach()
        c.private(truth(NOON, {'BUILDING_A': 1}))
        c.public(alert(NOON + 10, 'Elsewhere'))
        c.private(truth(NOON + 11, {'BUILDING_A': 1}))
        self.assertEqual(rules(c), ['alert_unmatched'])
        # Thirteen infested buildings: the engine lists twelve, so an absent one may hold aliens.
        crew = {f'BUILDING_B{i:02d}': 1 for i in range(12)}
        c = coach.Coach()
        c.private(truth(NOON, crew, listed=13))
        c.public(alert(NOON + 10, 'Elsewhere'))
        c.private(truth(NOON + 11, crew, listed=13))
        self.assertEqual(rules(c), [])

    def test_invalid_crew_sample_cannot_clear_a_building(self):
        c = coach.Coach()
        c.private(truth(NOON, {'BUILDING_A': 2}))
        c.public(alert(NOON + 1, 'A'))
        c.private(truth(NOON + 2, {}, listed=1))
        self.assertEqual(c.infested, {'BUILDING_A': NOON})
        c.private(truth(NOON + 3, {'BUILDING_A': 1}))
        self.assertEqual(rules(c), ['real_alert'])

    def test_truncated_list_keeps_clocks_and_reports_no_extra_sightings(self):
        first = {f'BUILDING_B{i:02d}': 1 for i in range(12)}
        shifted = {f'BUILDING_B{i:02d}': 1 for i in range(1, 13)}
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.private(truth(NOON + 1, first, listed=13))
        c.private(truth(NOON + 2, shifted, listed=13))
        c.private(truth(NOON + 3, first, listed=13))
        self.assertEqual(rules(c).count('new_infestation'), 12)
        self.assertEqual(c.infested['BUILDING_B00'], NOON + 1)

    def test_first_sample_is_a_baseline(self):
        c = coach.Coach()
        c.private(truth(NOON, {'BUILDING_A': 3}))
        self.assertEqual(rules(c), [])

    def test_unlocated_battle_does_not_clear_the_latest_alert(self):
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.private(truth(NOON + 1, {'BUILDING_A': 3, 'BUILDING_B': 1}))
        c.public(alert(NOON + 2, 'B'))
        c.private(truth(NOON + 3, {'BUILDING_A': 3, 'BUILDING_B': 1}))
        c.public({'observed': NOON + 4, 'ticks': str(NOON + 4), 'stage': 'BattleView'})
        c.private(truth(NOON + 5 * HOUR, {'BUILDING_A': 3, 'BUILDING_B': 1}))
        self.assertNotIn('lingering', rules(c))
        c.private(truth(NOON + 6 * HOUR + 1, {'BUILDING_A': 3, 'BUILDING_B': 1}))
        lingering = [f for f in c.findings if f['rule'] == 'lingering']
        self.assertEqual([f['text'].split()[0] for f in lingering], ['BUILDING_A', 'BUILDING_B'])

    def test_late_battle_and_reinfestation_do_not_count_as_fought(self):
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.private(truth(NOON + 1, {'BUILDING_A': 2}))
        c.public(alert(NOON + 2, 'A'))
        c.private(truth(NOON + 3, {'BUILDING_A': 2}))
        c.public({'observed': NOON + 4, 'ticks': str(NOON + 4), 'stage': 'BattleView'})
        c.private(truth(NOON + HOUR, {}))
        c.private(truth(NOON + 48 * HOUR, {'BUILDING_A': 1}))
        c.public({'observed': NOON + 49 * HOUR, 'ticks': str(NOON + 49 * HOUR), 'stage': 'BattleView'})
        c.private(truth(NOON + 60 * HOUR, {'BUILDING_A': 1}))
        self.assertEqual([f['evidence']['since'] for f in c.findings if f['rule'] == 'lingering'],
                         [NOON + 48 * HOUR])

    def test_oversized_squad_counts_only_craft_sent_after_the_alert(self):
        patrol = {'P': {'aboard': 8, 'at': 'BUILDING_A', 'home': False}}
        for aboard, at, expected in [(4, 'BUILDING_A', []), (5, 'BUILDING_A', ['oversized_squad']),
                                     (6, 'BUILDING_B', []), (7, '-', [])]:
            c = coach.Coach()
            c.private(truth(NOON, {}))
            c.public(city(NOON, transport=patrol))
            c.private(truth(NOON + 1, {'BUILDING_A': 2}))
            c.public(alert(NOON + 2, 'A'))
            c.public(city(NOON + 3, transport={**patrol, 'V1': {'aboard': aboard, 'at': None, 'home': False}}))
            c.private(truth(NOON + 4, {'BUILDING_A': 2}))
            c.public(city(NOON + 5, transport={**patrol, 'V1': {'aboard': aboard, 'at': at, 'home': False}}))
            self.assertEqual([r for r in rules(c) if r == 'oversized_squad'], expected, aboard)

    def test_new_pending_alert_blocks_old_squad_advice(self):
        crew = {f'BUILDING_B{i:02d}': 1 for i in range(11)}
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.private(truth(NOON + 1, {**crew, 'BUILDING_A': 1}))
        c.public(alert(NOON + 2, 'A'))
        c.private(truth(NOON + 3, {**crew, 'BUILDING_A': 1}, listed=13))
        c.public(alert(NOON + 4, 'C'))
        c.public(city(NOON + 5, transport={'V1': {'aboard': 6, 'at': 'BUILDING_A', 'home': False}}))
        c.public({'observed': NOON + 6, 'ticks': str(NOON + 6), 'stage': 'BattleView'})
        c.private(truth(NOON + 6 * HOUR + 1, {**crew, 'BUILDING_A': 1}, listed=13))
        self.assertNotIn('oversized_squad', rules(c))
        self.assertIn('BUILDING_A', [f['text'].split()[0] for f in c.findings if f['rule'] == 'lingering'])

    def test_no_lingering_after_a_building_leaves_a_truncated_list(self):
        crew = {f'BUILDING_B{i:02d}': 1 for i in range(12)}
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.private(truth(NOON + 1, crew, listed=14))
        rest = {k: v for k, v in crew.items() if k != 'BUILDING_B00'}
        c.private(truth(NOON + 6 * HOUR + 1, {**rest, 'BUILDING_B12': 1}, listed=13))
        texts = [f['text'] for f in c.findings if f['rule'] == 'lingering']
        self.assertEqual(len(texts), 11)
        self.assertFalse(any('B00' in x for x in texts))

    def test_each_alert_judged_at_its_own_sample(self):
        c = coach.Coach()
        c.private(truth(NOON, {}))
        c.public(alert(NOON + 5, 'A'))
        c.public(alert(NOON + 50, 'B'))
        c.private(truth(NOON + 40, {'BUILDING_A': 1}))
        c.private(truth(NOON + 60, {'BUILDING_B': 2}))
        self.assertEqual([r for r in rules(c) if 'alert' in r], ['real_alert', 'real_alert'])
        self.assertEqual(c.pending, [])

    def test_relation_marks_reported_per_crossing(self):
        # 30 -> -1 crosses 25 and 0; recovering to 5 and falling to -2 crosses 0 again;
        # reaching a mark exactly is not below it.
        c = coach.Coach()
        for i, relation in enumerate([30, 0, -1, 5, -2, -3]):
            c.private(truth(NOON + i, {}, relation=relation))
        found = [(f['evidence']['from'], f['evidence']['to']) for f in c.findings if f['rule'] == 'relation']
        self.assertEqual(found, [(30, 0), (0, -1), (5, -2)])

    def test_runway_and_drop_craft_from_checkpoint(self):
        c = coach.Coach()
        point = {'file': 'city-1.save', 'full_weeks_static': 3, 'payroll': 1, 'upkeep': 1,
                 'weekly_net_at_current_income': -1, 'human_city_ufos': {
                     'V1': {'type': 'Transporter', 'deposit_capacity': 6},
                     'V2': {'type': 'Probe', 'deposit_capacity': 0}}}
        c.private({**truth(NOON, {}), 'checkpoint': point})
        c.private(truth(NOON + 1, {'BUILDING_A': 2}))
        self.assertEqual(rules(c), ['runway', 'new_infestation'])
        self.assertEqual(c.craft_counts, {'Transporter': 1})
        self.assertEqual(c.findings[1]['evidence']['checkpoint'], 'city-1.save')


class Replay(unittest.TestCase):
    def test_logs_merged_in_observed_order(self):
        # The alert is logged publicly before the privileged sample that judges it; read in file
        # order (all public rows first) the alert would meet no sample and stay unjudged.
        with tempfile.TemporaryDirectory() as tmp:
            pub, priv = Path(tmp) / 'pub.jsonl', Path(tmp) / 'priv.jsonl'
            pub.write_text(json.dumps(alert(NOON + 10, 'A')) + '\n')
            later = json.dumps(truth(NOON + 20, {'BUILDING_A': 1}))
            priv.write_text(json.dumps(truth(NOON, {})) + '\n' + json.dumps(truth(NOON + 30, {}))[:9]
                            + '\n' + later[:15])
            replay = coach.Replay(pub, priv)
            self.assertEqual(replay.step(), 2)
            with priv.open('a') as f:
                f.write(later[15:] + '\n')
            self.assertEqual(replay.step(), 1)
            self.assertEqual(rules(replay.coach), ['new_infestation', 'real_alert'])
            priv.write_text(json.dumps(truth(NOON, {})) + '\n')     # replaced by a shorter log
            replay.step()
            self.assertEqual(rules(replay.coach), [])
            self.assertEqual(len(replay.coach.pending), 1)

    def test_delayed_public_writer_matches_replay(self):
        with tempfile.TemporaryDirectory() as tmp:
            pub, priv = Path(tmp) / 'pub', Path(tmp) / 'priv'
            priv.write_text(json.dumps(truth(NOON + 2, {'BUILDING_A': 1})) + '\n')
            replay = coach.Replay(pub, priv)
            replay.step()
            pub.write_text(json.dumps(alert(NOON, 'A')) + '\n')
            replay.step()
            self.assertEqual(rules(replay.coach), ['real_alert'])
            replacement = Path(tmp) / 'new'
            replacement.write_text(json.dumps(truth(NOON + 2, {'BUILDING_ELSEWHERE': 7})) + '\n')
            replacement.replace(priv)
            replay.step()
            self.assertEqual(rules(replay.coach), ['alert_unmatched'])

    def test_private_output_never_writes_through_links(self):
        with tempfile.TemporaryDirectory() as tmp:
            run, private = Path(tmp) / 'run', Path(tmp) / 'private'
            run.mkdir()
            private.mkdir()
            folder = private / 'coach'
            folder.symlink_to(run)
            with patch.multiple(coach, RUN=run, PRIVATE=private):
                with self.assertRaises(SystemExit):
                    coach.run(once=True)
                folder.unlink()
                folder.mkdir()
                target = run / 'public'
                target.write_text('unchanged')
                (folder / 'findings.jsonl').symlink_to(target)
                coach.run(once=True)
                self.assertEqual(target.read_text(), 'unchanged')
                self.assertEqual((folder / 'findings.jsonl').stat().st_mode & 0o777, 0o600)


if __name__ == '__main__':
    unittest.main()
