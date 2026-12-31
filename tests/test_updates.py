"""AppImage update protocol, package identity and safe replacement tests."""
from contextlib import contextmanager
from dataclasses import replace
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import MagicMock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'packaging/updater'))
import installation
import releases
from releases import UpdateError
sys.path.pop(0)
sys.path.insert(0, str(ROOT))
import sign_updates
sys.path.pop(0)


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.folder = Path(directory.name)
        self.key = self.folder / 'public.pem'
        self.private = self.folder / 'private.pem'
        subprocess.run(['openssl', 'genpkey', '-algorithm', 'ED25519', '-out', self.private], check=True)
        subprocess.run(['openssl', 'pkey', '-in', self.private, '-pubout', '-out', self.key], check=True)
        self.edition = 'x86_64-system-libs'
        self.info = dict(version='1.2.3', revision=1, edition=self.edition, channel='stable',
                         app='Vocum', key_sha256='0'*64)
        self.data = b'image' + installation.identity(dict(self.info, version='2.0.10'))
        self.target = dict(edition=self.edition, name='Vocum-2.0.10-x86_64-system-libs.AppImage',
                           revision=1, size=len(self.data), sha256=hashlib.sha256(self.data).hexdigest())
        self.doc = dict(schema=1, app='Vocum', platform='linux-appimage', version='2.0.10',
                        channel='stable', tag='release-2.0.10', expires=int(time.time()) + 300, targets=[self.target])

    def sign(self, raw):
        file = self.folder / 'manifest'
        file.write_bytes(raw)
        return subprocess.check_output(['openssl', 'pkeyutl', '-sign', '-rawin', '-inkey', self.private, '-in', file])

    def release(self):
        raw = json.dumps(self.doc).encode()
        signature = self.sign(raw)
        return releases.authenticate(raw, signature, self.key, self.edition), raw, signature

    def test_numerical_version_and_latest_download(self):
        item, _, _ = self.release()
        self.assertGreater(item.number, releases.order('2.0.9', 25))
        self.assertLess(item.number, releases.order('2.0.10', 2))
        self.assertEqual(item.url, 'https://github.com/iruixos/Vocum/releases/latest/download/'
                                   'Vocum-2.0.10-x86_64-system-libs.AppImage')

    def test_no_tag_prefix_dependency_or_signed_url_override(self):
        for tag in ('v2.0.10', 'release-2.0.10', 'production', 'build.99', 'brand-xyz'):
            with self.subTest(tag=tag), patch.dict(self.doc, tag=tag):
                self.assertEqual(self.release()[0].url, releases.ROOT + '/latest/download/' + self.target['name'])
        for tag in ('../a', 'foo//bar', 'release-2.0.10/..', '', 'bad?token', '..', '\n', 42, []):
            with self.subTest(tag=tag), patch.dict(self.doc, tag=tag), self.assertRaisesRegex(UpdateError, '^tag$'):
                self.release()
        second = dict(self.target, edition='x86_64-v3', name='Vocum-2.0.10-x86_64-v3-r2.AppImage', revision=2)
        with patch.dict(self.doc, targets=[self.target, second], tag='release-2.0.10-r2'):
            self.assertTrue(self.release()[0].url.endswith('/latest/download/' + self.target['name']))

    def test_prerelease_order_and_channel(self):
        versions = ['1.0.0', '1.0.1alpha2', '1.0.1-alpha.10', '1.0.1beta1', '1.0.1-rc.2', '1.0.1', '1.0.10']
        numbers = [releases.order(v, 1) for v in versions]
        self.assertEqual(numbers, sorted(set(numbers)))
        self.assertEqual(releases.channel_for(versions[1]), 'preview')
        self.assertEqual(releases.channel_for(versions[-1]), 'stable')
        for bad in ('1.0.0-preview', '1.0.0-rc.0', '1.0.0.rc.2', '1.0.0alpha', '1.0.1-rc.01', '1.0.0-rc.1/'):
            with self.subTest(bad=bad), self.assertRaises(UpdateError):
                releases.order(bad, 1)

    def atom(self, *hrefs):
        entries = ''.join(f'<entry><title>Fake 9.9.9</title><link rel="alternate" href="{href}"/></entry>'
                          for href in hrefs)
        return f'<feed xmlns="http://www.w3.org/2005/Atom">{entries}</feed>'.encode()

    def test_atom_accepts_only_unique_same_repo_links(self):
        prefix = releases.ROOT + '/tag/'
        raw = self.atom('http://github.com/iruixos/Vocum/releases/tag/wrong',
                        'https://github.com/other/repo/releases/tag/test', 'https://elsewhere.invalid/',
                        prefix + '../file', prefix + '%2E%2E%2Fbad', prefix + 'tag?bad', prefix + 'bad#fragment',
                        prefix + 'valid', prefix + 'valid', prefix + 'early%2B1',
                        *(prefix + str(i) for i in range(10)))
        with patch('releases.read_small', return_value=raw) as request:
            tags = releases.atom_tags()
            self.assertEqual(tags, ['valid', 'early+1', '0', '1', '2'])
            request.assert_called_once_with('https://github.com/iruixos/Vocum/releases.atom',
                                            releases.ATOM_LIMIT, 'feed')
        self.assertIn('/download/early%2B1/', releases.asset_url('file', 'early+1'))
        with self.assertRaises(UpdateError):
            releases.asset_url('file', 'evil/../../bad')

    def test_atom_rejects_bad_xml_and_ignores_html_links(self):
        for raw in (b'<not-a-feed/>', b'\xff', b'<feed>', b'<!DOCTYPE feed>' + self.atom(),
                    b'<!ENTITY x "a">' + self.atom(), self.atom().decode().encode('utf-16')):
            with patch('releases.read_small', return_value=raw), self.assertRaisesRegex(UpdateError, 'feed'):
                releases.atom_tags()
        html = self.atom().replace(b'</feed>', b'<entry><content><link href="' +
                                   (releases.ROOT + '/tag/bad').encode() + b'"/></content></entry></feed>')
        with patch('releases.read_small', return_value=html):
            self.assertEqual(releases.atom_tags(), [])
        with patch('releases.response', return_value=io.BytesIO(b'X' * (releases.ATOM_LIMIT + 1))), \
             self.assertRaises(UpdateError):
            releases.atom_tags()

    def pair(self, version):
        target = dict(self.target, name=self.target['name'].replace('2.0.10', version))
        doc = dict(self.doc, version=version, channel=releases.channel_for(version), targets=[target])
        raw = json.dumps(doc).encode()
        return raw, self.sign(raw)

    def test_stable_only_does_not_request_atom_or_offer_preview(self):
        pair = self.pair('2.0.11-rc.1')
        with patch('releases.atom_tags') as feed, patch('releases.metadata', side_effect=pair):
            with self.assertRaisesRegex(UpdateError, 'channel'):
                releases.latest(self.key, self.edition)
            feed.assert_not_called()
        with patch('releases.atom_tags') as feed, patch('releases.metadata', side_effect=self.pair('2.0.10')):
            self.assertIsNone(releases.latest(self.key, self.edition)[0].source_tag)
            feed.assert_not_called()

    def test_atom_selects_highest_verified_version_not_feed_order(self):
        stable = self.pair('2.0.10')
        early, newest = self.pair('2.0.11-beta.9'), self.pair('2.0.11-rc.1')
        altered = self.pair('9.9.9')[0]
        files = [*stable, *early, altered, b'x' * 64, *newest, *self.pair('2.0.10-rc.1'), UpdateError('missing')]
        tags = ['beta', 'tampered', 'unrelated-label', 'old', 'empty']
        with patch('releases.atom_tags', return_value=tags), patch('releases.metadata', side_effect=files):
            item, raw, sig = releases.latest(self.key, self.edition, include_prereleases=True)
        self.assertEqual((raw, sig), newest)
        self.assertEqual(item.version, '2.0.11-rc.1')
        self.assertEqual(item.url, releases.ROOT + '/download/unrelated-label/Vocum-2.0.11-rc.1-'
                                   'x86_64-system-libs.AppImage')

    def test_atom_optional_on_failure_and_never_replaces_stable_with_older_build(self):
        stable, older = self.pair('2.0.10'), self.pair('2.0.10-rc.2')
        with patch('releases.atom_tags', side_effect=UpdateError('feed')), \
             patch('releases.metadata', side_effect=stable):
            item, _, _ = releases.latest(self.key, self.edition, include_prereleases=True,
                                        current=releases.order('2.0.9', 1))
            self.assertIsNone(item.source_tag)
        with patch('releases.atom_tags', side_effect=UpdateError('feed')), \
             patch('releases.metadata', side_effect=stable), self.assertRaisesRegex(UpdateError, 'feed'):
            releases.latest(self.key, self.edition, include_prereleases=True, current=item.number)
        with patch('releases.atom_tags', return_value=['old']), \
             patch('releases.metadata', side_effect=[*stable, *older]):
            result = releases.latest(self.key, self.edition, include_prereleases=True)
            self.assertEqual(result[0], item)

    def test_conflicting_highest_release_is_not_selected_by_feed_order(self):
        stable = self.pair('2.0.10')
        builds = [self.picker_manifest('2.1.0beta1', digest=c * 64) for c in 'ab']
        for first, second in [builds, builds[::-1]]:
            with patch('releases.atom_tags', return_value=['one', 'two']), \
                 patch('releases.metadata', side_effect=[*stable, *first, *second]), \
                 self.assertRaisesRegex(UpdateError, 'conflict'):
                releases.latest(self.key, self.edition, include_prereleases=True)

    def test_invalid_preview_cannot_mean_up_to_date(self):
        stable = self.pair('2.0.10')
        with patch('releases.atom_tags', return_value=['beta', 'bare']), \
             patch('releases.metadata', side_effect=[*stable, self.pair('2.1.0beta1')[0],
                                                    b'x' * 64, UpdateError('missing')]), \
             self.assertRaisesRegex(UpdateError, 'signature'):
            releases.latest(self.key, self.edition, include_prereleases=True, current=releases.order('2.0.10', 1))

    def test_new_stable_has_priority_when_finishing_beta(self):
        with patch('releases.atom_tags') as feed, patch('releases.metadata', side_effect=self.pair('1.3.0')):
            release, _, _ = releases.latest(self.key, self.edition, include_prereleases=True,
                                            current=releases.order('1.3.0beta8', 1))
            self.assertEqual(release.version, '1.3.0')
            self.assertIsNone(release.source_tag)
            feed.assert_not_called()

    def test_numeric_prerelease_and_missing_stable(self):
        candidate = self.pair('2.0.11')
        with patch('releases.atom_tags', return_value=['candidate']), \
             patch('releases.metadata', side_effect=[UpdateError('missing'), *candidate]):
            item, _, _ = releases.latest(self.key, self.edition, include_prereleases=True)
            self.assertEqual(item.source_tag, 'candidate')
            self.assertEqual(item.version, '2.0.11')

    def test_three_editions_with_no_stable_baseline(self):
        version, tag = '1.3.0beta4', 'beta-1.3.0-4'
        targets = [dict(self.target, edition=edition, name=f'Vocum-{version}-{edition}.AppImage')
                   for edition in ('x86_64', 'x86_64-v3', 'x86_64-system-libs')]
        raw = json.dumps(dict(self.doc, version=version, tag=tag, channel='preview', targets=targets)).encode()
        preview = raw, self.sign(raw)
        stable = self.pair('1.2.4')
        with patch('releases.metadata', side_effect=stable), self.assertRaisesRegex(UpdateError, 'edition'):
            releases.latest(self.key, 'x86_64')
        for target in targets:
            with patch('releases.atom_tags', return_value=[tag]), \
                 patch('releases.metadata', side_effect=[*stable, *preview]):
                item, _, _ = releases.latest(self.key, target['edition'], include_prereleases=True)
                self.assertEqual(item.name, target['name'])
                self.assertEqual(item.source_tag, tag)

    def picker_manifest(self, version, *editions, digest=None, expires=None):
        editions = editions or (self.edition,)
        targets = [dict(self.target, edition=e, name=f'Vocum-{version}-{e}.AppImage',
                        sha256=digest or hashlib.sha256((version + e).encode()).hexdigest()) for e in editions]
        raw = json.dumps(dict(self.doc, version=version, targets=targets, channel=releases.channel_for(version),
                              expires=expires or self.doc['expires'], tag='release-' + version)).encode()
        return raw, self.sign(raw)

    def test_picker_is_ordered_opt_in_and_cached_only_within_limits(self):
        latest = self.picker_manifest('1.3.0')
        docs = {name: self.picker_manifest(v) for name, v in (
            ('earlier', '1.2.3'), ('second', '1.2.4'), ('early', '1.3.0beta7'), ('current', '1.3.0beta8'),
            ('numeric', '1.3.1'), ('promoted', '1.3.0'))}
        cache = {}

        def read(name, size, tag=None):
            return (docs[tag] if tag else latest)[name.endswith('.sig')]

        def menu(previews=True, refresh=False):
            return releases.version_choices(self.key, self.edition, releases.order('1.3.0beta8', 1),
                                            include_prereleases=previews, cache=cache, refresh=refresh)

        with patch('releases.atom_tags', return_value=list(docs)) as tags, \
             patch('releases.metadata', side_effect=read) as fetch:
            result = menu()
            self.assertEqual([(c.release.version, c.prerelease) for c in result],
                             [('1.3.0', False), ('1.2.4', False), ('1.2.3', False),
                              ('1.3.1', True), ('1.3.0beta7', True)])
            self.assertIsNone(result[0].release.source_tag)
            self.assertFalse(result.warning)
            fetch.reset_mock()
            previous = dict(cache)
            self.assertEqual(menu(), result)
            self.assertEqual(fetch.call_count, 2)  # Latest is always live.
            self.assertEqual(previous, cache)
            self.assertEqual(menu(False), result[:3])
            tags.side_effect = UpdateError('limited')
            partial = menu()
            self.assertEqual(partial.warning, 'limited')
            self.assertEqual(partial[:3], result[:3])
            for tag, pair in cache.items():
                cache[tag] = replace(pair, fetched=pair.fetched - releases.PICKER_CACHE_SECONDS)
            self.assertEqual(menu(), result[:1])
            self.assertEqual(cache, {})
            tags.side_effect = None
            self.assertEqual(menu(), result)
            docs['early'] = self.picker_manifest('1.3.0beta7', expires=1)
            docs['earlier'] = docs['earlier'][0], b'X' * 64
            tags.return_value.remove('numeric')
            refreshed = menu(refresh=True)
            self.assertEqual(refreshed, result[:2])
            self.assertEqual(refreshed.warning, 'verification')
            self.assertTrue({'earlier', 'early', 'numeric'}.isdisjoint(cache))
            docs['promoted'] = self.picker_manifest('1.3.0', digest='a'*64)
            with self.assertRaisesRegex(UpdateError, 'conflict'):
                menu(refresh=True)
            self.assertFalse(cache)

    def test_previous_stable_survives_sixteen_previews_but_still_needs_signed_proof(self):
        current = releases.order('1.3.0', 1)
        latest = self.picker_manifest('1.3.0', *releases.EDITIONS)
        earlier = self.picker_manifest('1.2.4', self.edition, 'x86_64-v3')
        tag = 'release-1.2.4'
        previews = [f'beta-1.3.0-{i}' for i in range(16, 0, -1)]
        tags = ['release-1.3.0', *previews, tag]
        docs = {None: latest, tags[0]: latest, tag: earlier}
        for i in range(16, 7, -1):
            docs[f'beta-1.3.0-{i}'] = self.picker_manifest(f'1.3.0beta{i}', *releases.EDITIONS)
        index = releases.PublicationIndex({}, (tags[0], tag))
        cached = {}
        def browse(edition=self.edition, previews=False, legacy=False, **kw):
            return releases.version_choices(self.key, edition, current, include_prereleases=previews,
                                            legacy=legacy, cache=cached, index=lookup, **kw)

        def read(leaf, limit, source=None):
            if source not in docs:
                raise UpdateError('missing')
            return docs[source][leaf.endswith('.sig')]

        lookup = MagicMock(return_value=index)
        with patch('releases.atom_tags', side_effect=lambda n: tags[:n]), \
                patch('releases.metadata', side_effect=read) as fetch:
            for edition in releases.EDITIONS:
                cached.clear()
                fetch.reset_mock()
                one, = browse(edition, legacy=True)
                self.assertEqual(one.release.edition, self.edition if edition == self.edition else 'x86_64-v3')
                self.assertEqual((one.release.version, one.release.source_tag, one.prerelease), ('1.2.4', tag, False))
                self.assertLessEqual(fetch.call_count, 2 + 2 * releases.MAX_CHOICES)
                options = browse(edition, True, True)
                self.assertEqual(options[0], one)
                self.assertTrue(all(c.prerelease for c in options[1:]))
                self.assertEqual(len(options), 10)
            self.assertEqual(browse('x86_64').warning, 'hardware')
            self.assertFalse(browse('x86_64'))
            self.assertEqual(browse()[0].release.version, '1.2.4')
            # Refreshed withdrawal removes the tag and its cached proof.
            lookup.return_value = releases.PublicationIndex({}, (tags[0],))
            self.assertFalse(browse(refresh=True))
            self.assertNotIn(tag, cached)
            lookup.return_value = index
            for invalid in (self.picker_manifest('1.2.3'), self.picker_manifest('1.2.4', expires=1),
                            (earlier[0], b'x' * 64), self.picker_manifest('1.3.0beta9')):
                docs[tag] = invalid
                with self.assertRaisesRegex(UpdateError, 'verification'):
                    browse(refresh=True)
                self.assertNotIn(tag, cached)
            docs[tag] = earlier
            self.assertEqual(browse()[0].release.version, '1.2.4')
            lookup.side_effect = UpdateError('offline')
            incomplete = browse(refresh=True)
            self.assertFalse(incomplete)
            self.assertEqual(incomplete.warning, 'history')
            lookup.side_effect = UpdateError('limited')
            cached.clear()
            fetch.reset_mock()
            with self.assertRaisesRegex(UpdateError, 'limited'):
                browse()
            self.assertEqual(fetch.call_count, 2)  # Latest only, no retry after throttling.

    def test_public_index_skips_ambiguous_unpublished_and_foreign_hints(self):
        row = dict(tag_name='release-1.2.4', published_at='2026-12-18T18:30:00Z', draft=False,
                   prerelease=False, url='https://invalid.example/never-fetch')
        items = [dict(row, draft=True), dict(row, prerelease=True), dict(row, prerelease=0),
                 dict(row, draft=None), dict(row, tag_name='release-1.2.4/other'), row]
        with patch('releases.read_small', return_value=json.dumps(items).encode()) as fetch:
            self.assertEqual(releases.publication_index().stable, ('release-1.2.4',))
            fetch.assert_called_once_with(releases.DATES_URL, 2 * 1024 * 1024, 'missing')

    def test_dates_never_confer_eligibility(self):
        stamp = '2026-12-18T18:30:00Z'
        rows = [dict(tag_name=tag, published_at=date) for tag, date in (
            ('release-1.2.4', stamp), ('../tag', stamp), ('time', stamp[:-1]),
            ('invalid', '2026-02-30T00:00:00Z'), (None, stamp))]
        rows.append(dict(tag_name='private', published_at=stamp, draft=True))
        with patch('releases.read_small', return_value=json.dumps(rows).encode()):
            self.assertEqual(releases.publication_index().dates, {'release-1.2.4': stamp})
        with patch('releases.read_small', return_value=b'{"tag_name":true}'), self.assertRaises(UpdateError):
            releases.publication_index()

    def test_legacy_is_manual_bundled_only_and_bound_to_old_versions(self):
        for version in ('1.2.4', '1.3.0beta1', '1.3.0beta3'):
            pair = self.picker_manifest(version, 'x86_64-v3', self.edition)
            with self.assertRaisesRegex(UpdateError, 'edition'):
                releases.picker_item(*pair, self.key, 'x86_64', previews=True)
            for e in ('x86_64', self.edition, 'x86_64-v3'):
                item = releases.picker_item(*pair, self.key, e, previews=True, legacy=True)
                self.assertEqual(item.edition, 'x86_64-v3' if e == 'x86_64' else e)
            both = self.picker_manifest(version, 'x86_64-v3', 'x86_64')
            self.assertEqual(releases.picker_item(*both, self.key, 'x86_64', previews=True,
                                                  legacy=True).edition, 'x86_64')
        for pair in (self.picker_manifest('1.3.0beta4', 'x86_64-v3'), self.picker_manifest('1.2.4')):
            with self.assertRaisesRegex(UpdateError, 'edition'):
                releases.picker_item(*pair, self.key, 'x86_64', previews=True, legacy=True)
        pair = self.picker_manifest('1.2.4', 'x86_64-v3')
        with patch('releases.metadata', side_effect=pair), self.assertRaisesRegex(UpdateError, 'edition'):
            releases.latest(self.key, 'x86_64')

    def test_cuda_scan_never_falls_back_to_an_unknown_device(self):
        for text, available in ((b'{"gpus":[{"id":"demo"}]}', True), (b'{"gpus":[]}', False),
                                (b'{"gpus":[{"name":"demo"}]}', False), (b'{}', False), (b'!', False)):
            with patch('installation.subprocess.run', return_value=subprocess.CompletedProcess(
                    [], 0, stdout=text)) as probe:
                self.assertEqual(installation.supports_legacy_cuda(), available)
                self.assertEqual(probe.call_args.args[0][-1], '--list-gpus')
        with patch('installation.subprocess.run', side_effect=OSError):
            self.assertFalse(installation.supports_legacy_cuda())

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_no_cuda_or_old_host_cannot_choose_gpu_only_downloads(self):
        old = releases.picker_item(*self.picker_manifest('1.2.4', 'x86_64-v3'), self.key, 'x86_64-v3')
        new = releases.picker_item(*self.picker_manifest('1.3.0beta16', 'x86_64-v3'), self.key,
                                   'x86_64-v3', previews=True)
        info = dict(self.info, version='1.3.0', edition='x86_64-v3')
        image = self.copy()
        image.write_bytes(b'current' + installation.identity(info))
        install = self.installation(image=image, info=info)
        for gpu, v3, warning in ((False, True, 'cuda'), (True, False, 'hardware')):
            offers = releases.VersionList([releases.Choice(old, False), releases.Choice(new, True)], '')
            with patch('installation.supports_legacy_cuda', return_value=gpu), \
                    patch('installation.supports_legacy_v3', return_value=v3), \
                    patch('installation.version_choices', return_value=offers):
                choices = install.list_versions(include_prereleases=True)
                self.assertEqual(choices.warning, warning)
                self.assertEqual([c.release for c in choices], [new])
                self.assertNotIn(old.digest, install.choices)

    def test_legacy_host_gate_requires_both_isa_and_glibc(self):
        supported = b'  x86-64-v3 (supported, searched)\n'
        for libc, line, ok in [('glibc 2.42', supported, False), ('other 3.0', supported, False),
                               (None, supported, False), ('glibc 2.43', b'x86-64-v3', False),
                               ('glibc 2.43', supported, True), ('glibc 2.44', supported, True)]:
            with patch('installation.os.confstr', return_value=libc), patch(
                    'installation.subprocess.run', return_value=subprocess.CompletedProcess([], 0, line)):
                self.assertEqual(installation.supports_legacy_v3(), ok)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    @patch('installation.supports_legacy_cuda', return_value=True)
    def test_legacy_single_use_consent_and_target_recheck(self, _cuda):
        info = dict(self.info, edition='x86_64', version='1.3.0beta8', channel='preview')
        image = self.copy()
        image.write_bytes(b'old' + installation.identity(info))
        install = self.installation(image=image, info=info)
        pair = self.picker_manifest('1.2.4', 'x86_64-v3')
        with patch('releases.metadata', side_effect=lambda name, *args: pair[name.endswith('.sig')]), \
             patch('releases.atom_tags', return_value=['older']), \
             patch('installation.supports_legacy_v3', return_value=False) as supported, \
             patch.object(install, 'stage') as stage:
            with self.assertRaisesRegex(UpdateError, 'edition'):
                install.list_versions(include_prereleases=False)
            supported.return_value = True
            choice, = install.list_versions(include_prereleases=False)
            digest = choice.release.digest
            for legacy in (False, True):
                with self.assertRaisesRegex(UpdateError, 'selection'):
                    install.select(digest, None, include_prereleases=False, legacy=legacy)
            install.list_versions(include_prereleases=False)
            supported.return_value = False
            with self.assertRaisesRegex(UpdateError, 'incompatible'):
                install.select(digest, None, include_prereleases=False, legacy=True)
            stage.assert_not_called()
            self.assertIsNone(install.selected)
            self.assertNotIn('highest', install.state)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_reconfirm_selection_without_lowering_automatic_update_floor(self):
        install = self.installation()
        with self.fixture_feed():
            pending = install.check(lambda *args: None)
        state = install.state.copy()
        pair = self.picker_manifest('1.2.2')
        with patch('releases.metadata', side_effect=[*pair, *pair, *self.picker_manifest('1.2.2', digest='b'*64)]), \
             patch('releases.atom_tags', return_value=['same']):
            choice, = install.list_versions(include_prereleases=False)
            self.assertEqual(install.release, pending)
            with self.assertRaisesRegex(UpdateError, 'selection'):
                install.select(choice.release.digest, None, include_prereleases=False)
        self.assertEqual(install.pending.read_bytes(), self.data)
        self.assertIsNone(install.release)
        install.remember(choice.release, choice=choice)
        self.assertEqual(install.state, state)
        with self.assertRaisesRegex(UpdateError, 'downgrade'):
            install.remember(choice.release)
        with self.assertRaisesRegex(UpdateError, 'downgrade'):
            install.remember(replace(pending, digest='c'*64), choice=choice)

    def test_publisher_checks_atom_using_discovered_tag(self):
        item, raw, proof = self.release()
        with patch('sign_updates.atom_tags', return_value=['missing', 'real-name']), \
             patch('sign_updates.metadata', side_effect=[UpdateError('missing'), raw, proof]), \
             patch('sign_updates.download') as fetch, patch('builtins.print'):
            sign_updates.verify_github(raw, proof, [item], prerelease=True)
            self.assertIn('/download/real-name/', fetch.call_args.args[0].url)
        with patch('sign_updates.atom_tags', return_value=['mismatch']), \
             patch('sign_updates.metadata', side_effect=[raw, b'bad']), \
             patch('sign_updates.download') as fetch, self.assertRaisesRegex(UpdateError, 'signature'):
            sign_updates.verify_github(raw, proof, [item], prerelease=True)
        fetch.assert_not_called()

    def test_signature_required_before_parsing(self):
        _, raw, signature = self.release()
        for data, sig in ((raw + b' ', signature), (b'{', signature), (raw, signature[:-1])):
            with self.assertRaises(UpdateError):
                releases.authenticate(data, sig, self.key, self.edition)
        with self.assertRaisesRegex(UpdateError, 'edition'):
            releases.authenticate(raw, signature, self.key, 'x86_64-v3')

    def test_signed_bad_metadata(self):
        for field, value in [('schema', True), ('app', 'LinkWatch'), ('platform', 'flatpak'),
                             ('tag', '../release-2.0.10'), ('version', '2.0.10alpha2'),
                             ('channel', 'preview'), ('expires', 1), ('targets', [self.target]*2)]:
            with self.subTest(field=field), patch.dict(self.doc, {field: value}), self.assertRaises(UpdateError):
                self.release()
        for field, value in [('name', '../update'), ('name', 'https://example.org'), ('size', True),
                             ('sha256', 'a'*63), ('size', releases.MAX_SIZE+1), ('revision', 0)]:
            with self.subTest(field=field), patch.dict(self.target, {field: value}), self.assertRaises(UpdateError):
                self.release()
        duplicate = json.dumps(self.doc).replace('{', '{"schema": 1, ', 1).encode()
        with self.assertRaises(UpdateError):
            releases.authenticate(duplicate, self.sign(duplicate), self.key, self.edition)

    def test_no_untrusted_redirects(self):
        with patch('http.client.HTTPSConnection') as connection:
            reply = connection.return_value.getresponse.return_value.__enter__.return_value
            reply.status = 302
            for target in ['http://github.com/x', 'https://github.com.evil.invalid', 'file:///tmp/x',
                           'https://token@github.com/', '//example.org', '/loop']:
                connection.reset_mock()
                reply.getheader.return_value = target
                with self.subTest(target=target), self.assertRaises(UpdateError):
                    releases.metadata(releases.NAME, releases.LIMIT)
                self.assertLessEqual(connection.call_count, 5)
                self.assertTrue(all(call.args[0] == 'github.com' for call in connection.call_args_list))

    def test_network_failures_and_limits(self):
        with patch('http.client.HTTPSConnection') as connection:
            reply = connection.return_value.getresponse.return_value.__enter__.return_value
            for status, error in ((404, 'missing'), (429, 'limited'), (403, 'limited'), (503, 'offline')):
                reply.status = status
                with self.subTest(status=status), self.assertRaisesRegex(UpdateError, error):
                    releases.metadata(releases.NAME, releases.LIMIT)
            reply.status = 200
            reply.getheader.side_effect = lambda name, default=None: '70000' if name == 'Content-Length' else default
            with self.assertRaises(UpdateError):
                releases.metadata(releases.NAME, releases.LIMIT)
            reply.read1.assert_not_called()
            connection.return_value.request.side_effect = TimeoutError
            with self.assertRaisesRegex(UpdateError, 'offline'):
                releases.metadata(releases.NAME, releases.LIMIT)

    def test_missing_file_after_redirect_identifies_the_requested_asset(self):
        item, _, _ = self.release()
        with patch('http.client.HTTPSConnection') as connection:
            redirect, missing = MagicMock(), MagicMock()
            redirect.__enter__.return_value.status = 302
            redirect.__enter__.return_value.getheader.return_value = 'https://release-assets.githubusercontent.com/opaque'
            missing.__enter__.return_value.status = 404
            for query, code in [(lambda: releases.metadata(releases.NAME, releases.LIMIT), 'missing'),
                                (lambda: releases.metadata(releases.NAME + '.sig', 64), 'signature_missing'),
                                (lambda: releases.download(item, io.BytesIO(), lambda *_: None), 'asset_missing')]:
                connection.return_value.getresponse.side_effect = [redirect, missing]
                with self.subTest(code=code), self.assertRaisesRegex(UpdateError, '^' + code + '$'):
                    query()

    def test_check_public_release_uses_local_signed_urls_and_hashes(self):
        item, raw, proof = self.release()
        with patch('releases.response', side_effect=map(io.BytesIO, [raw, proof, self.data])) as get, \
             patch('builtins.print'):
            sign_updates.verify_github(raw, proof, [item])
            self.assertEqual([call.args[0] for call in get.call_args_list], [
                releases.ROOT + '/latest/download/updates-v1.json',
                releases.ROOT + '/latest/download/updates-v1.json.sig', item.url])
        for bodies, message in [([b'wrong'], 'updates-v1.json differs'),
                                ([raw, b'wrong'], 'updates-v1.json.sig differs'),
                                ([raw, proof, b'wrong'], 'latest/download/.*corrupt')]:
            with patch('releases.response', side_effect=map(io.BytesIO, bodies)), \
                 self.assertRaisesRegex(UpdateError, message):
                sign_updates.verify_github(raw, proof, [item])

    def test_refetch_mismatched_metadata_only_once(self):
        item, raw, signature = self.release()
        for last in (signature, b'x' * 64):
            with patch('releases.metadata', side_effect=[raw, b'x' * 64, raw, last]) as get, \
                 patch.object(releases, 'time', wraps=time) as clock:
                # Keep subprocess timeout polling on the real clock.
                clock.sleep = MagicMock()
                if last == signature:
                    self.assertEqual(releases.latest(self.key, self.edition)[0], item)
                else:
                    with self.assertRaisesRegex(UpdateError, 'signature'):
                        releases.latest(self.key, self.edition)
                self.assertEqual(get.call_count, 4)
                clock.sleep.assert_called_once_with(1)

    def test_reject_damaged_or_excess_data(self):
        item, _, _ = self.release()
        for payload in [self.data[1:], b'X' + self.data[1:], self.data+b'X']:
            with patch('releases.response', return_value=io.BytesIO(payload)), self.assertRaises(UpdateError):
                releases.download(item, io.BytesIO(), lambda *a: None)

    def copy(self):
        image = self.folder / 'renamed.AppImage'
        image.write_bytes(b'old' + installation.identity(self.info))
        image.chmod(0o700)
        return image

    def installation(self, image=None, info=None):
        install = installation.Installation(image or self.copy(), info or self.info, self.key)
        def close():
            for name in ('image_fd', 'parent_fd', 'folder_fd'):
                fd = getattr(install, name, None)
                if fd is not None:
                    os.close(fd)
        self.addCleanup(close)
        return install

    @contextmanager
    def fixture_feed(self, payload=None, runtime=b'{"event":"runtime"}'):
        real_run = subprocess.run
        with patch('installation.latest', return_value=self.release()), \
             patch('releases.response', return_value=io.BytesIO(payload or self.data)), \
             patch('installation.subprocess.run') as runner:
            def probe(args, **kwargs):
                if args[-1] == '--version':
                    return subprocess.CompletedProcess(args, 0, stdout=b'Vocum 2.0.10\n')
                if args[-1] == '--check-runtime':
                    return subprocess.CompletedProcess(args, 0 if runtime else 1, stdout=runtime)
                return real_run(args, **kwargs)
            runner.side_effect = probe
            yield

    def test_preflight_never_passes_unknown_flags_to_legacy_images(self):
        item = self.release()[0]
        for version in installation.CUDA_ONLY:
            flags = ['--version']
            if version not in installation.LEGACY_V3:
                flags.append('--check-runtime')
            flags.append('--check')
            output = {'--version': f'Vocum {version}\n'.encode(), '--check-runtime': b'{"event":"runtime"}',
                      '--check': b'{"event":"check","gpu":"demo"}'}
            with patch('installation.subprocess.run', side_effect=lambda args, **kw:
                       subprocess.CompletedProcess(args, 0, stdout=output[args[-1]])) as runner:
                installation.probe_target(self.folder / 'pending', replace(item, version=version))
                self.assertEqual([call.args[0][-1] for call in runner.call_args_list], flags)
                output['--check'] = b'{"event":"error"}'
                with self.assertRaisesRegex(UpdateError, 'cuda'):
                    installation.probe_target(self.folder / 'pending', replace(item, version=version))

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_gui_without_a_working_audio_helper_never_becomes_ready(self):
        install = self.installation()
        old = install.image.read_bytes()
        for runtime in [b'', b'invalid', b'{"event":"error"}', b'[]']:
            with self.fixture_feed(runtime=runtime), self.assertRaisesRegex(UpdateError, 'incompatible'):
                install.check(lambda *a: None)
            self.assertIsNone(install.release)
            self.assertEqual(install.image.read_bytes(), old)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_sync_failure_after_exchange_restores_original_without_quarantining(self):
        install = self.installation()
        old = install.image.read_bytes()
        with self.fixture_feed():
            install.check(lambda *a: None)
        install.prepare()
        with patch.object(install, 'sync', side_effect=[OSError('failed sync'), None]), \
             self.assertRaisesRegex(OSError, 'failed sync'):
            install.swap()
        self.assertEqual(install.image.read_bytes(), old)
        self.assertEqual(install.pending.read_bytes(), self.data)
        state = json.loads(install.state_file.read_text())
        self.assertNotIn('trial', state)
        self.assertNotIn('failed', state)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_damaged_download_not_executable(self):
        install = self.installation()
        with self.fixture_feed(b'truncated'), self.assertRaisesRegex(UpdateError, 'corrupt'):
            install.check(lambda *a: None)
        self.assertFalse(install.pending.exists())
        self.assertFalse((install.folder / 'partial').exists())
        self.assertIsNone(install.release)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_recheck_pending_before_exit(self):
        install = self.installation()
        old = install.image.read_bytes()
        with self.fixture_feed():
            install.check(lambda *a: None)
        install.pending.write_bytes(b'tampered')
        with self.assertRaisesRegex(UpdateError, 'corrupt'):
            install.prepare()
        self.assertEqual(install.image.read_bytes(), old)
        # A rejected attempt leaves the running copy accessible to other launches.
        self.installation(install.image)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_multiple_sessions_block_restart(self):
        install = self.installation()
        second = self.installation(install.image)
        with self.fixture_feed():
            install.check(lambda *a: None)
        with self.assertRaisesRegex(UpdateError, 'busy'):
            second.reserve()
        with self.assertRaisesRegex(UpdateError, 'busy'):
            install.prepare()
        fcntl.flock(second.image_fd, fcntl.LOCK_UN)
        install.prepare()
        self.assertIn('trial', json.loads(install.state_file.read_text()))

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_previous_signed_release_cannot_be_replayed_or_replaced(self):
        install = self.installation()
        with self.fixture_feed():
            install.check(lambda *a: None)
        with patch.dict(self.doc, {'version': '2.0.9', 'tag': 'release-2.0.9'}), \
             patch.dict(self.target, {'name': self.target['name'].replace('2.0.10', '2.0.9')}), \
             self.fixture_feed(), self.assertRaisesRegex(UpdateError, 'downgrade'):
            install.check(lambda *a: None)
        with patch.dict(self.target, {'sha256': 'a' * 64}), self.fixture_feed(), \
             self.assertRaisesRegex(UpdateError, 'downgrade'):
            install.check(lambda *a: None)
        self.assertEqual(install.pending.read_bytes(), self.data)
        self.assertIsNone(install.release)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_stable_and_previews_share_replay_protection(self):
        install = self.installation()
        item, _, _ = self.release()
        install.state = {'highest': [*releases.order('2.0.9', 1), 'a' * 64]}
        with self.assertRaisesRegex(UpdateError, 'downgrade'):
            install.remember(replace(item, version='2.0.8', source_tag='early'))
        early = replace(item, source_tag='early', version='2.0.11')
        install.remember(early)
        install.remember(item)  # 2.0.10 stable is still eligible after declining 2.0.11.
        with self.assertRaisesRegex(UpdateError, 'downgrade'):
            install.remember(replace(early, source_tag=None, digest='b' * 64))
        install.remember(replace(early, source_tag=None))  # unchanged promotion
        self.assertEqual(install.state['highest'], [*early.number, early.digest])

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_interrupted_exchange_reconciles_only_recorded_files(self):
        install = self.installation()
        with self.fixture_feed():
            install.check(lambda *a: None)
        install.prepare()
        install.swap()
        fcntl.flock(install.folder_fd, fcntl.LOCK_UN)
        resumed = self.installation(install.image, dict(self.info, version='2.0.10'))
        old = install.pending.read_bytes()
        resumed.pending.write_bytes(b'unknown file')
        with self.assertRaisesRegex(UpdateError, 'changed'):
            resumed.reserve()
        self.assertIn('trial', json.loads(resumed.state_file.read_text()))
        resumed.pending.write_bytes(old)
        resumed.reserve()
        self.assertNotIn('trial', json.loads(resumed.state_file.read_text()))
        self.assertEqual(install.image.read_bytes(), self.data)
        self.assertEqual(resumed.pending.read_bytes(), old)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_insufficient_space_preserves_previous_image(self):
        install = self.installation()
        old = install.image.read_bytes()
        with self.fixture_feed(), patch('shutil.disk_usage') as usage, self.assertRaisesRegex(UpdateError, 'space'):
            usage.return_value.free = 0
            install.check(lambda *a: None)
        self.assertFalse(install.pending.exists())
        self.assertEqual(install.image.read_bytes(), old)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_recheck_live_after_exit(self):
        install = self.installation()
        with self.fixture_feed():
            install.check(lambda *a: None)
        install.prepare()
        install.image.unlink()
        install.image.write_bytes(b'a different file')
        install.image.chmod(0o700)
        with self.assertRaisesRegex(UpdateError, 'changed'):
            install.swap()
        self.assertEqual(install.image.read_bytes(), b'a different file')

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_no_edition_substitution_or_linked_files(self):
        original = self.copy()
        alias = self.folder / 'alias'
        alias.symlink_to(original)
        with self.assertRaises(UpdateError):
            installation.Installation(alias, self.info, self.key)
        with self.assertRaises(UpdateError):
            installation.Installation(original, dict(self.info, edition='x86_64-v3'), self.key)
        os.link(original, self.folder / 'hard')
        with self.assertRaises(UpdateError):
            installation.Installation(original, self.info, self.key)

    @unittest.skipIf(os.getuid() == 0, 'Desktop users only')
    def test_same_or_newer_local_version_does_not_download(self):
        install = self.installation()
        with patch('installation.latest', return_value=self.release()), patch('installation.download') as fetch:
            for local in ('2.0.10', '3.0.0'):
                install.current = releases.order(local, 1)
                self.assertIsNone(install.check(lambda *a: None))
            fetch.assert_not_called()
            self.assertFalse(install.folder.exists())
