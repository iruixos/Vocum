"""Boundaries between the panel, independent AppImage process and release signer."""
import json
import os
from pathlib import Path
import sys
import unittest
from unittest.mock import ANY, patch, Mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'packaging/updater'))
import supervisor
from installation import clean_env, command
from releases import Choice, PublicationIndex, Release, UpdateError, VersionList, order
sys.path.pop(0)


class SessionTests(unittest.TestCase):
    def setUp(self):
        self.item = Release('1.2.4', 1, 60, 'a'*64, 'Vocum-1.2.4-x86_64-v3.AppImage')
        self.install = Mock(release=self.item, selected=None, current=order('1.2.3', 2))
        self.install.check.return_value = self.item
        self.started = dict(type='started', version='1.2.3')
        self.check = dict(type='check', include_prereleases=False)
        self.approve = dict(type='install', id=self.item.digest, resume=True)

    def session(self, *messages, **env):
        reader, sender = os.pipe()
        receiver, writer = os.pipe()
        session = supervisor.Session((reader, writer), self.install,
                                     dict(version='1.2.3', revision=2, edition='x86_64-v3'))
        with os.fdopen(sender, 'wb') as stream:
            for data in messages:
                stream.write(data if isinstance(data, bytes) else json.dumps(data).encode() + b'\n')
        with patch.dict(os.environ, env, clear=True):
            session.serve()
        with os.fdopen(receiver, 'rb') as replies:
            return session, [json.loads(line) for line in replies]

    def test_wrong_version_and_unframed_commands_never_start(self):
        for message in [self.check, dict(self.started, version='1.2.0'), b'[]\n', b'{}', b'a'*4097]:
            session, replies = self.session(message, self.check)
            self.assertFalse(replies)
            self.assertIsNone(session.confirmed)
        self.install.check.assert_not_called()

    def test_acknowledge_bound_to_primary_and_matching_revision(self):
        reader, writer = os.pipe()
        with os.fdopen(reader, 'rb') as ack:
            _, messages = self.session(self.started, VOCUM_UPDATE_RESULT='updated', VOCUM_UPDATE_ACK=str(writer))
            self.assertEqual(ack.read(), b'1.2.3 2\n')
        self.assertEqual(messages[0]['result'], 'updated')
        _, messages = self.session(self.started, VOCUM_UPDATE_RESULT='updated')
        self.assertEqual(messages[0]['result'], '')

    def test_exact_consent_required_for_replacement(self):
        for bad in [dict(self.approve, id='0'*64), dict(self.approve, resume=1),
                    dict(type='install', id=self.item.digest)]:
            session, messages = self.session(self.started, self.check, bad)
            self.assertEqual(messages[-1], dict(type='error', code='changed'))
            self.assertIsNone(session.confirmed)
            self.assertFalse(session.resume)
        self.install.prepare.assert_not_called()

    def test_preparation_failure_never_requests_exit(self):
        self.install.prepare.side_effect = UpdateError('busy')
        session, messages = self.session(self.started, self.check, self.approve)
        self.assertIsNone(session.confirmed)
        self.assertFalse(session.resume)
        self.assertEqual(messages[-1], dict(type='error', code='busy'))

    def test_preview_preference_and_restart(self):
        session, messages = self.session(self.started, dict(self.check, include_prereleases=True), self.approve)
        self.install.check.assert_called_once_with(session.progress, include_prereleases=True)
        self.assertEqual([m['type'] for m in messages], ['hello', 'checking', 'ready', 'quit'])
        self.assertEqual(messages[-1]['id'], self.item.digest)
        self.assertTrue(session.resume)
        self.assertTrue(messages[-2]['can_resume'])
        self.assertIsNotNone(session.confirmed)

    def test_forward_update_never_resumes_a_different_or_unknown_mic_profile(self):
        for old, new, allowed in [('1.3.0beta8', '1.3.0', False), ('1.2.3', '1.3.0beta9', False),
                                  ('1.3.0beta9', '1.3.0-rc.1', False),
                                  ('1.3.0beta8', '1.3.0beta9', True)]:
            self.install.current = order(old, 1)
            early = 'beta' in new or 'rc' in new
            item = Release(new, 1, 60, self.item.digest, 'test', 'early' if early else None, 'x86_64-v3')
            self.install.release = self.install.check.return_value = self.install.select.return_value = item
            for picker in (False, True):
                self.install.prepare.reset_mock()
                self.install.selected = Choice(item, early) if picker else None
                request = dict(type='select' if picker else 'check', id=item.digest, include_prereleases=True)
                approve = dict(request, type='switch' if picker else 'install', resume=True, legacy_v3=False)
                session, replies = self.session(self.started, request, approve)
                self.assertIs(replies[-2]['can_resume'], allowed)
                self.assertIs(session.resume, allowed)
                if not allowed:
                    self.assertEqual(replies[-1], dict(type='error', code='selection'))
                    self.install.prepare.assert_not_called()
                    session, replies = self.session(self.started, request, dict(approve, resume=False))
                    self.assertFalse(session.resume)
                self.assertEqual(replies[-1]['type'], 'quit')
                self.install.prepare.assert_called_once()

    def test_launch_arguments_and_environment(self):
        image = Path('/home/user/Apps/My Vocum.AppImage')
        env = dict(VOCUM_APPIMAGE_EXTRACTED='1', APPIMAGE='stale', APPDIR='/tmp/stale', ARGV0='--login-filter',
                   VOCUM_UPDATE_ACK='99', VOCUM_UPDATE_FD='77,89', VOCUM_UPDATE_RESULT='updated', HOME='/home/user')
        with patch.dict(os.environ, env, clear=True):
            self.assertEqual(command(image), [str(image), '--appimage-extract-and-run'])
            self.assertEqual(clean_env(), {'HOME': '/home/user'})

    def test_browse_refresh_and_discretionary_date_labels(self):
        item = Release('1.2.2', 1, 60, 'b'*64, 'Vocum-1.2.2-x86_64-v3.AppImage',
                       'previous', 'x86_64-v3')
        choices = VersionList([Choice(item, False)], '')
        self.install.list_versions.return_value = choices
        msg = dict(type='versions', include_prereleases=False)
        date = '2026-12-01T00:00:00Z'
        with patch('supervisor.publication_index', side_effect=[PublicationIndex({'previous': date}), UpdateError('offline')]) as dates:
            _, replies = self.session(self.started, msg, msg, dict(msg, refresh=True))
        self.assertEqual(dates.call_count, 2)
        self.assertEqual(self.install.list_versions.call_count, 3)
        self.install.list_versions.assert_called_with(include_prereleases=False, refresh=True, index=ANY)
        for message in replies[1:]:
            self.assertEqual(message['type'], 'versions')
            row, = message['items']
            self.assertEqual(row['published_at'], date)
            self.assertTrue(row['downgrade'])
            self.assertFalse(row['legacy_v3'])
        choices.warning = 'limited'
        with patch('supervisor.publication_index') as dates:
            _, messages = self.session(self.started, msg)
            dates.assert_not_called()
            self.assertEqual(messages[-1]['warning'], 'limited')
        self.install.prepare.assert_not_called()

    def test_downgrade_requires_dedicated_approval_and_cannot_resume(self):
        item = Release('1.2.2beta1', 1, 60, 'b'*64, 'Vocum-1.2.2beta1-x86_64-v3.AppImage',
                       'older', 'x86_64-v3')
        self.install.selected = Choice(item, True)
        self.install.release = self.install.select.return_value = item
        pick = dict(type='select', id=item.digest, include_prereleases=True, legacy_v3=False)
        approve = dict(pick, type='switch', resume=False)
        for msg in [dict(approve, type='install'), dict(approve, include_prereleases=False),
                    dict(approve, legacy_v3=True), dict(approve, id='x'), dict(approve, resume=True)]:
            session, replies = self.session(self.started, pick, msg)
            self.assertIsNone(session.confirmed)
            self.assertEqual(replies[-1]['type'], 'error')
        self.install.prepare.assert_not_called()
        session, replies = self.session(self.started, pick, approve)
        self.install.select.assert_called_with(item.digest, session.progress, include_prereleases=True, legacy=False)
        self.assertEqual([m['type'] for m in replies], ['hello', 'ready', 'quit'])
        self.assertTrue(replies[1]['selected'] and replies[1]['downgrade'])
        self.assertFalse(session.resume)
        self.assertIsNotNone(session.confirmed)
        self.install.prepare.assert_called_once()

    def test_install_command_cannot_authorize_an_older_build(self):
        self.install.current = order('1.3.0beta8', 1)
        for msg in [self.approve, dict(self.approve, type='switch'), dict(type='select', id='x',
                     include_prereleases=1, legacy_v3=True), dict(type='versions', refresh='yes')]:
            session, replies = self.session(self.started, msg)
            self.assertIsNone(session.confirmed)
            self.assertIn('code', replies[-1])
        self.install.prepare.assert_not_called()
        self.install.select.assert_not_called()
        self.install.list_versions.assert_not_called()

    def test_failed_launch_and_slow_launch_are_distinct(self):
        with patch('supervisor.launch', return_value='waiting'):
            self.assertEqual(supervisor.restart(self.install, False), 0)
        self.install.restore.assert_not_called()
        with patch('supervisor.launch', side_effect=['failed', 'started']) as launch, patch('supervisor.os.close'):
            self.assertEqual(supervisor.restart(self.install, False), 0)
            self.install.restore.assert_called_once()
            self.assertEqual(launch.call_args.args[2], 'restored')

    def test_matching_process_exit_and_consent(self):
        # The control window cannot authorize a swap through its exit code alone.
        info = json.dumps(dict(version='1.2.3', revision=1)).encode()
        for code, consent, resume, expected in [(0, True, True, None), (42, False, False, None),
                (43, True, False, False), (42, True, True, False), (43, True, True, True)]:
            proc = Mock()
            proc.wait.return_value = code
            def respond(session):
                session.confirmed = supervisor.time.monotonic() if consent else None
                session.resume = resume
                for fd in session.channel:
                    os.close(fd)
            with self.subTest(code=code, consent=consent, resume=resume), \
                 patch.object(Path, 'read_bytes', return_value=info), patch('supervisor.signal.signal'), \
                 patch('supervisor.os.umask'), patch('supervisor.Session.serve', respond), \
                 patch('supervisor.subprocess.Popen', return_value=proc), patch('supervisor.restart') as restart, \
                 patch('supervisor.threading.Thread') as thread:
                thread.side_effect = lambda target, **_: Mock(start=target)
                supervisor.main()
                if expected is None:
                    restart.assert_not_called()
                else:
                    self.assertIs(restart.call_args.args[1], expected)
