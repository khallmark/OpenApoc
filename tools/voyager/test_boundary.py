"""Offline boundary tests. Fixtures are created in temporary folders; no game or run data needed.

Run: PYTHONPATH=tools:tools/voyager python3 -m unittest tools/voyager/test_boundary.py
"""
import socket
import tempfile
import unittest
from pathlib import Path
from unittest.mock import Mock, patch
from zipfile import ZipFile

import diagnostics
import observer
import watch_city as city

POLICY = city.POLICY.read_text()
# Shaped like a city.jsonl record: the clock plus snapshot(), as harness strings.
STATE = {'ticks': '1175040', 'balance': '612340', 'income': '0', 'score': '38', 'funding_cut': '0',
         'labs': 'skill=24:RESEARCH_ALIEN_GAS(102/300)', 'busy': '2', 'available_topics': '5',
         'fit': '10', 'home': '10', 'crew': {}}


def table(tag, rows):
    return f'<{tag}>' + ''.join(f'<entry><key>{k}</key><value>{v}</value></entry>' for k, v in rows.items()) + f'</{tag}>'


def health(now, full):
    return f'<modified_stats><health>{now}</health></modified_stats><current_stats><health>{full}</health></current_stats>'


# A save in the engine's layout: two X-COM soldiers on 600 a week, one injured, and an alien;
# one built 1000-a-week lab and one under construction; 5000 cash and 200 income; one alien
# craft over the human city that can drop 2 + 3 crew.
SAVE = {
    'gamestate.xml': '<gamestate><gameTime><ticks>99</ticks></gameTime>'
                     + table('agent_salary', {'Soldier': '600'}) + '</gamestate>',
    'gamestate/agent_types.xml': table('agent_types', {'AT_HUMAN': '<role>Soldier</role>'}),
    'gamestate/agents.xml': table('agents', {
        'A1': '<owner>ORG_X-COM</owner><type>AT_HUMAN</type>' + health(30, 50),
        'A2': '<owner>ORG_X-COM</owner><type>AT_HUMAN</type>' + health(50, 50),
        'A3': '<owner>ORG_ALIEN</owner><type>AT_HUMAN</type>' + health(1, 50)}),
    'gamestate/facility_types.xml': table('facility_types', {'FAC_LAB': '<weeklyCost>1000</weeklyCost>'}),
    'gamestate/player_bases.xml': table('player_bases', {'BASE_1': '<facilities>'
        '<entry><type>FAC_LAB</type><buildTime>0</buildTime></entry>'
        '<entry><type>FAC_LAB</type><buildTime>5</buildTime></entry></facilities>'}),
    'gamestate/organisations.xml': table('organisations', {
        'ORG_X-COM': '<balance>5000</balance><income>200</income>',
        'ORG_GOVERNMENT': '<takenOver>false</takenOver>',
        'ORG_A': '<infiltrationValue>7</infiltrationValue>'}),
    'gamestate/research.xml': '<research>' + table('topics', {
        'RESEARCH_DIMENSION_PROBE': '<dependencies><research><entry><type>All</type><topics>'
                                    '<entry>RESEARCH_A</entry><entry>RESEARCH_B</entry></topics></entry></research></dependencies>',
        'RESEARCH_BIO-TRANSPORT': '',
        'RESEARCH_THE_ALIEN_DIMENSION': '',
        'RESEARCH_A': '<man_hours>10</man_hours><man_hours_progress>10</man_hours_progress>',
        'RESEARCH_B': '<man_hours>10</man_hours><man_hours_progress>3</man_hours_progress>'}) + '</research>',
    'gamestate/vehicle_types.xml': table('vehicle_types', {'UFO_P': '<name>Probe</name><crew_deposit>'
        '<entry><key>a</key><value>2</value></entry><entry><key>b</key><value>3</value></entry></crew_deposit>'}),
    'gamestate/vehicles.xml': table('vehicles', {
        'V1': '<owner>ORG_ALIEN</owner><city>CITYMAP_HUMAN</city><type>UFO_P</type>'
              '<position><x>1</x><y>2</y><z>3</z></position>',
        'V2': '<owner>ORG_ALIEN</owner><city>CITYMAP_ALIEN</city><type>UFO_P</type>',
        'V3': '<owner>ORG_X-COM</owner><city>CITYMAP_HUMAN</city><type>UFO_P</type>'}),
}


class Boundary(unittest.TestCase):
    def test_private_files_and_network_denied(self):
        with tempfile.TemporaryDirectory() as tmp:
            files = [Path(tmp) / 'private-novice-901' / 'latest.json', Path(tmp) / 'run' / 'delivery.save']
            for path in files:
                path.parent.mkdir(mode=0o700)
                path.write_bytes(b'{"tactical": 1}')
                with path.open('rb') as f:
                    self.assertTrue(f.read(1))
            with socket.socket() as listener:
                listener.bind(('127.0.0.1', 0))
                listener.listen()
                with socket.create_connection(listener.getsockname()):
                    listener.accept()[0].close()
                probe = '''
import socket
for op in [lambda: open(%r), lambda: open(%r), lambda: socket.socket().connect(%r)]:
    try:
        op()
    except PermissionError:
        print('denied')
''' % (str(files[0]), str(files[1]), listener.getsockname())
                with city.player(probe) as child:
                    self.assertEqual(child.communicate(timeout=4)[0], b'denied\n' * 3)
                    self.assertEqual(child.returncode, 0)

    def test_city_decisions(self):
        frame = dict(stage='CityView', ufos_on_screen=False, busy=2, funding_cut=False)
        with city.player(POLICY) as child:
            self.assertEqual(city.decide(child, frame), b'advance\n')
            self.assertEqual(city.decide(child, frame), b'continue\n')
            for change in [dict(busy=1), dict(funding_cut=True), dict(ufos_on_screen=True)]:
                self.assertEqual(city.decide(child, frame | change), b'review\n')
            notice = dict(stage='NotificationScreen', notice=city.DELIVERY.split('=', 1)[1])
            self.assertEqual(city.decide(child, notice), b'ack_delivery\n')
            self.assertEqual(city.decide(child, notice | {'notice': 'Other'}), b'review\n')

    def test_controller(self):
        for source, expected in [(POLICY, 1), ('input(); print("gs infiltrated")', 0)]:
            h = Mock()
            h.status.return_value.stage = 'CityView'
            h.gs.return_value = {'ticks': STATE['ticks']}
            h.screen_craft.side_effect = [[], [(1, 2, False)]]
            with tempfile.TemporaryDirectory() as tmp, patch.object(city, 'RUN', Path(tmp)), \
                    patch.object(city, 'snapshot', return_value=STATE), city.player(source) as child:
                city.watch(h, Mock(h=h), child)
            self.assertEqual(h.key.call_count, expected)
            self.assertEqual(h.ok.call_count, expected)
            self.assertTrue(all(c.args == ('time',) for c in h.gs.call_args_list))
            h.send.assert_not_called()
            h.control.assert_not_called()

    def test_harness_commands_approved(self):
        run = city.RUN
        reads = ['status', 'gs funds', 'control TEXT_NOTIFICATION get']
        actions = ['control BUTTON_RESUME', 'key 4', f'save {run}/city-1175040.save',
                   f'screenshot {run}/watch-1.png']
        refused = ['key 9', 'click 10 10', 'control BUTTON_RESUME set 1', 'action research',
                   f'save {run}/../city-1.save', '/tmp/x.save', 'save /tmp/city-1.save',
                   'gs time\nkey 5', 'gs time key', 'quit', '']
        for approved, allowed in [(observer.read_only, reads), (city.approved, reads + actions)]:
            h = observer.Guarded(approved)
            with patch.object(observer.Harness, 'send', return_value='OK') as sent:
                for line in allowed:
                    self.assertEqual(h.send(line), 'OK')
                for line in refused + [x for x in actions if x not in allowed]:
                    with self.assertRaises(observer.HarnessError, msg=line):
                        h.send(line)
            self.assertEqual([c.args[0] for c in sent.call_args_list], allowed)

    def test_checkpoint_survives_a_changed_save(self):
        whole = {'payroll': 1200, 'injuries': {'A1': [30, 50]}, 'upkeep': 1000,
                 'weekly_net_at_current_income': -2000, 'cash_after_one_week_static': 3000,
                 'full_weeks_static': 2, 'government_taken_over': False, 'infiltration_by_org': {'ORG_A': '7'},
                 'research_requirements': {
                     'RESEARCH_DIMENSION_PROBE': [{'rule': 'All', 'completed': {'RESEARCH_A': True, 'RESEARCH_B': False}}],
                     'RESEARCH_BIO-TRANSPORT': [], 'RESEARCH_THE_ALIEN_DIMENSION': []},
                 'human_city_ufos': {'V1': {'type': 'Probe', 'position': ['1', '2', '3'], 'deposit_capacity': 5}}}
        # A later engine drops a watched topic, the government and the craft type table.
        changed = dict(SAVE)
        del changed['gamestate/vehicle_types.xml']
        changed['gamestate/research.xml'] = SAVE['gamestate/research.xml'].replace(
            '<entry><key>RESEARCH_THE_ALIEN_DIMENSION</key><value></value></entry>', '')
        changed['gamestate/organisations.xml'] = SAVE['gamestate/organisations.xml'].replace(
            '<entry><key>ORG_GOVERNMENT</key><value><takenOver>false</takenOver></value></entry>', '')
        with tempfile.TemporaryDirectory() as tmp:
            reports = []
            for name, files in [('whole.save', SAVE), ('changed.save', changed)]:
                with ZipFile(Path(tmp) / name, 'w') as archive:
                    for member, text in files.items():
                        archive.writestr(member, text)
                reports.append(diagnostics.checkpoint(Path(tmp) / name))
        self.assertEqual(reports[0], {'file': 'whole.save', 'ticks': '99', 'unreadable': {}, **whole})
        self.assertEqual(set(reports[1].pop('unreadable')),
                         {'RESEARCH_THE_ALIEN_DIMENSION', 'politics', 'alien_craft'})
        whole['research_requirements']['RESEARCH_THE_ALIEN_DIMENSION'] = None
        for lost in ('government_taken_over', 'infiltration_by_org', 'human_city_ufos'):
            del whole[lost]
        self.assertEqual(reports[1], {'file': 'changed.save', 'ticks': '99', **whole})

    def test_runway_skipped_without_staff(self):
        broken = dict(SAVE)
        del broken['gamestate/agent_types.xml']
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 'broken.save'
            with ZipFile(path, 'w') as archive:
                for member, text in broken.items():
                    archive.writestr(member, text)
            report = diagnostics.checkpoint(path)
        self.assertEqual(set(report['unreadable']), {'staff', 'runway'})
        self.assertNotIn('weekly_net_at_current_income', report)
        self.assertEqual(report['upkeep'], 1000)

    def test_private_folder_must_be_outside_run(self):
        with tempfile.TemporaryDirectory() as tmp:
            run = Path(tmp) / 'Run'
            (run / 'inner').mkdir(parents=True)
            (Path(tmp) / 'link').symlink_to(run)
            beside = Path(tmp) / 'private-Run'
            self.assertFalse(diagnostics.inside(beside, run) or diagnostics.inside(run, beside))
            self.assertTrue(diagnostics.inside(run / 'new' / 'private', run))
            self.assertTrue(diagnostics.inside(Path(tmp) / 'link' / 'private', run))
            self.assertTrue(diagnostics.inside(run / 'inner', run / 'inner'))
            self.assertTrue(diagnostics.inside(run / 'inner', run))
            if (Path(tmp) / 'run').exists():  # case-insensitive volume, as on macOS by default
                self.assertTrue(diagnostics.inside(Path(tmp) / 'run' / 'private', run))

    def test_alert_hides_alien_count(self):
        h = Mock()
        for crew, owner, threat in [(3, 'ORG_GOVERNMENT', 0), (12, 'ORG_OTHER', 1)]:
            # Harness::Status replaces every space in the stage detail with an underscore.
            h.status.return_value.raw = ('OK stage=AlertScreen w=1280 h=720 mouse=0,0 port=18101 '
                                         f'detail=alert_building=Eden_Mansions_crew={crew}_owner={owner}'
                                         f'_threatens_base={threat}_selected_agents=0_boarding=-_soldier_rows=-')
            self.assertEqual(observer.visible(h, 'AlertScreen'), {'alert_building': 'Eden_Mansions'})

    def test_unknown_alert_detail_is_not_published(self):
        h = Mock()
        for detail in ['none', '-_crew=2_owner=X', 'A_owner=X_crew=3', 'A_crew=bad', 'A_owner=X']:
            h.status.return_value.raw = f'OK stage=AlertScreen detail=alert_building={detail}'
            self.assertEqual(observer.visible(h, 'AlertScreen'), {'alert_building': 'none'}, detail)


if __name__ == '__main__':
    unittest.main()
