import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import wiring

HEADER = '''#pragma once
// A rule header, free of MFC.
namespace Gate
{
enum class Verdict { Accept, Refuse };
class Counter
{
public:
	bool Take(int nCount);
};
inline bool MayPass(int nCount) { return nCount < 3; }
}
enum Colour { ColourRed, ColourBlue };
const int LARGEST_GATE = 9;
inline int PlainRule(int nValue) { return nValue; }
'''

TEST = '#include "Gate.h"\nint main() { return 0; }\n'

DOOR_H = '''#pragma once
#include "Gate.h"
class CDoor
{
public:
	bool OpenDoor(int nCount);
	Gate::Counter m_oCounter;
};
'''

DOOR = '''#include "StdAfx.h"
#include "Door.h"

bool CDoor::OpenDoor(int nCount)
{
	if ( ! Gate::MayPass( nCount ) )
		return false;
	return m_oCounter.Take( nCount );
}

void CDoor::Paint()
{
	SetColour( ColourRed, _T("a label") );
	Log( PlainRule( 1 ) );
	Log( LARGEST_GATE );
}
'''

HOUSE = '''#include "StdAfx.h"

void CHouse::Enter()
{
	if ( Gate::MayPass( 1 ) )
		m_pDoor->OpenDoor( 1 );
	if ( Gate::MayPass( 2 ) )
		Knock( _T("hello"),
			Gate::Verdict::Accept );
}

void CHouse::Leave()
{
	Rest();
}
'''


def fixture(**changes):
    files = {
        'shareaza/Gate.h': HEADER,
        'shareaza/Door.h': DOOR_H,
        'shareaza/Door.cpp': DOOR,
        'shareaza/House.cpp': HOUSE,
        'tests/gate/test_gate.cpp': TEST,
    }
    files.update({{'texts': wiring.TEXTS, 'intended': wiring.INTENDED}[k]: v for k, v in changes.items()})
    return files


class WiringTest(unittest.TestCase):

    def edited(self, path, old, new, files=None):
        files = dict(files or fixture())
        self.assertIn(old, files[path], 'the fixture has no such text')
        files[path] = files[path].replace(old, new, 1)
        return files

    def compare(self, new, old=None):
        return wiring.compare(old or fixture(), new)

    def assertLost(self, new, name, old=None):
        summary, failed = self.compare(new, old)
        self.assertTrue(failed, summary)
        self.assertIn('### Lost\n', summary)
        self.assertIn(f'- `{name}`, ', summary.split('### Lost\n', 1)[1].split('\n### ', 1)[0])
        return summary

    def assertListed(self, new, section, text, old=None):
        """The summary has the section with the text, and the comparison does not fail."""
        summary, failed = self.compare(new, old)
        self.assertFalse(failed, summary)
        self.assertIn(f'### {section}', summary)
        self.assertIn(text, summary.split(f'### {section}', 1)[1].split('\n### ', 1)[0])

    def assertNothing(self, new, old=None):
        summary, failed = self.compare(new, old)
        self.assertFalse(failed, summary)
        self.assertIn('No use was lost, moved or changed.', summary)

    def test_unchanged_code(self):
        self.assertNothing(fixture())

    # Lost uses, one for each kind

    def test_a_removed_call(self):
        summary = self.assertLost(
            self.edited('shareaza/Door.cpp', '! Gate::MayPass( nCount )', 'nCount > 9'), 'Gate::MayPass')
        self.assertIn('`Gate::MayPass`, 3 to 2 in all', summary)
        self.assertIn('`Door.cpp` CDoor::OpenDoor: 1 to 0', summary)
        self.assertIn('Gate::MayPass\t3\t2', summary)

    def test_a_removed_call_through_a_member(self):
        self.assertLost(self.edited('shareaza/Door.cpp', 'm_oCounter.Take( nCount )', 'true'), 'm_oCounter.Take')

    def test_a_removed_call_through_a_local_variable(self):
        for variables in ('oMine', 'oFirst, oMine', 'oFirst, * oMine = NULL, oLast'):
            with self.subTest(variables):
                local = self.edited('shareaza/House.cpp', 'Rest();', f'Gate::Counter {variables};\n\toMine.Take( 1 );')
                self.assertLost(self.edited('shareaza/House.cpp', 'oMine.Take( 1 );', '', local), 'oMine.Take', local)

    def test_a_call_through_a_variable_counts_once(self):
        old = self.edited('shareaza/House.cpp', 'void CHouse::Leave()', 'void CHouse::Admit()')
        old = self.edited('shareaza/House.cpp', 'Rest();', 'Gate::MayPass( 3 );\n\tm_oCounter.Admit( 1 );', old)
        new = self.edited('shareaza/House.cpp', 'm_oCounter.Admit( 1 );', '', old)
        self.assertNotIn('call:Admit', self.assertLost(new, 'm_oCounter.Admit', old))

    def test_a_removed_global_name(self):
        self.assertLost(self.edited('shareaza/Door.cpp', 'PlainRule( 1 )', '1'), 'PlainRule')
        self.assertLost(self.edited('shareaza/Door.cpp', 'ColourRed', '0'), 'ColourRed')
        self.assertLost(self.edited('shareaza/Door.cpp', 'LARGEST_GATE', '9'), 'LARGEST_GATE')

    def test_another_value_of_a_scoped_enum(self):
        self.assertLost(self.edited('shareaza/House.cpp', 'Verdict::Accept', 'Verdict::Refuse'),
                        'Gate::Verdict::Accept')

    def test_a_declaration_is_no_call(self):
        new = self.edited('shareaza/Door.h', '\tbool OpenDoor(int nCount);\n', '')
        self.assertNothing(new)

    def test_a_removed_call_of_a_function_that_uses_a_rule(self):
        self.assertLost(self.edited('shareaza/House.cpp', 'm_pDoor->OpenDoor( 1 )', 'Rest()'), 'call:OpenDoor')

    def test_a_call_left_only_in_a_comment(self):
        for comment in ('// m_oCounter.Take( nCount );', '/* m_oCounter.Take(\n nCount ); */',
                        'Log( _T("m_oCounter.Take( nCount )") );', 'Log( LR"x("\nm_oCounter.Take( nCount );)x" );'):
            with self.subTest(comment):
                self.assertLost(self.edited('shareaza/Door.cpp', 'return m_oCounter.Take( nCount );', comment),
                                'm_oCounter.Take')

    def test_a_call_inside_if_0(self):
        block = '\n#if 0 // off\n\tm_oCounter.Take( nCount );\n#{}\n\treturn true;\n#endif\n'
        for other in ('else', 'elif 1', 'elif 0\n\tm_oCounter.Take( nCount );'):
            with self.subTest(other):
                self.assertLost(self.edited('shareaza/Door.cpp', '\treturn m_oCounter.Take( nCount );',
                                            block.format(other)), 'm_oCounter.Take')

    def test_a_call_after_a_block_inside_if_0(self):
        self.assertLost(self.edited('shareaza/Door.cpp', '\treturn m_oCounter.Take( nCount );',
                                    '#if 0\n#if 1\n#endif\n\tm_oCounter.Take( nCount );\n#endif'), 'm_oCounter.Take')

    def test_a_call_in_the_else_of_if_0_counts(self):
        call = '\treturn m_oCounter.Take( nCount );'
        for other in ('else', 'elif 1'):
            with self.subTest(other):
                self.assertNothing(self.edited('shareaza/Door.cpp', call, f'#if 0\n\tOld();\n#{other}\n{call}\n#endif'))

    def test_code_that_only_looks_like_if_0_counts(self):
        call = '\treturn m_oCounter.Take( nCount );'
        for before, after in (('/*\n#if 0\n*/\n', ''), ('#if 0 || 1\n', '\n#endif')):
            with self.subTest(before):
                self.assertNothing(self.edited('shareaza/Door.cpp', call, before + call + after))

    def test_a_function_that_lost_its_rule_keeps_its_callers(self):
        new = self.edited('shareaza/Door.cpp', '! Gate::MayPass( nCount )', 'nCount > 9')
        new = self.edited('shareaza/Door.cpp', 'm_oCounter.Take( nCount )', 'true', new)
        self.assertNotIn('call:OpenDoor', self.assertLost(new, 'Gate::MayPass'))

    def test_two_uses_lost_and_one_new_elsewhere(self):
        new = self.edited('shareaza/House.cpp', 'Gate::MayPass( 1 )', 'true')
        new = self.edited('shareaza/House.cpp', 'Gate::MayPass( 2 )', 'true', new)
        new = self.edited('shareaza/House.cpp', 'Rest();', 'Gate::MayPass( 3 );', new)
        self.assertIn('`Gate::MayPass`, 3 to 2 in all', self.assertLost(new, 'Gate::MayPass'))

    # Uses that the reviewer reads

    def test_a_use_moved_to_another_file(self):
        new = self.edited('shareaza/Door.cpp', 'PlainRule( 1 )', '1')
        new = self.edited('shareaza/House.cpp', 'Rest();', 'Log( PlainRule( 1 ) );', new)
        self.assertListed(new, 'Moved', '`PlainRule`: `Door.cpp` CDoor::Paint: 1 to 0; now also in `House.cpp` '
                                        'CHouse::Leave')

    def test_a_changed_argument(self):
        self.assertListed(self.edited('shareaza/Door.cpp', 'Take( nCount )', 'Take( 0 )'), 'Changed',
                          'before: ``return m_oCounter.Take( nCount );``\n  - after: ``return m_oCounter.Take( 0 );``')

    def test_a_changed_argument_beside_a_new_use(self):
        self.assertListed(self.edited('shareaza/House.cpp', 'Gate::MayPass( 1 )', 'Gate::MayPass( 3 ) && Gate::MayPass( 4 )'),
                          'Changed', 'before: ``if ( Gate::MayPass( 1 ) )``')

    def test_a_changed_argument_on_the_next_line(self):
        calls = self.edited('shareaza/House.cpp', 'Rest();', 'Gate::MayPass(\n\t\t7 );')
        self.assertListed(self.edited('shareaza/House.cpp', '7', '8', calls), 'Changed', 'Gate::MayPass( 8 );', calls)

    def test_a_name_that_may_be_something_else(self):
        # m_oCounter is a tested type in one class and something else in another
        for path, old, new in (('shareaza/Door.h', 'class CDoor', 'struct COther\n{\n\tint m_oCounter;\n};\nclass CDoor'),
                               ('shareaza/Door.cpp', 'SetColour(', 'int m_oCounter = 0;\n\tSetColour(')):
            with self.subTest(path):
                files = self.edited(path, old, new)
                self.assertListed(self.edited('shareaza/Door.cpp', 'm_oCounter.Take( nCount )', 'true', files),
                                  'Lost, unsure', '`m_oCounter.Take`', files)

    def test_a_condition_is_no_declaration(self):
        old = self.edited('shareaza/Door.cpp', 'SetColour(', 'if ( m_bOpen && m_oCounter ) SetColour(')
        self.assertLost(self.edited('shareaza/Door.cpp', 'm_oCounter.Take( nCount )', 'true', old), 'm_oCounter.Take', old)

    def test_a_name_that_is_something_else_in_another_file(self):
        old = self.edited('shareaza/House.cpp', 'Rest();', 'int m_oCounter = 0;')
        self.assertLost(self.edited('shareaza/Door.cpp', 'm_oCounter.Take( nCount )', 'true', old), 'm_oCounter.Take', old)

    def test_a_removed_call_through_a_pointer_or_an_array(self):
        for declared, call in (('std::unique_ptr< Gate::Counter > m_pMine;', 'm_pMine->Take( 1 );'),
                               ('Gate::Counter m_pMine[ 4 ];', 'm_pMine[ nDoor + 1 ].Take( 1 );'),
                               ('Gate::Counter* m_pMine;', 'm_pMine->Take( 1 );')):
            with self.subTest(declared):
                old = self.edited('shareaza/Door.h', 'Gate::Counter m_oCounter;', 'Gate::Counter m_oCounter;\n\t' + declared)
                old = self.edited('shareaza/House.cpp', 'Rest();', call, old)
                self.assertLost(self.edited('shareaza/House.cpp', call, '', old), 'm_pMine.Take', old)

    def test_a_removed_call_of_a_function_of_the_file(self):
        helper = 'static bool Fits()\n{\n\treturn Gate::MayPass( 7 );\n}\n\nvoid CHouse::Leave()'
        old = self.edited('shareaza/House.cpp', 'void CHouse::Leave()', helper)
        old = self.edited('shareaza/House.cpp', 'Rest();', 'Fits();', old)
        self.assertLost(self.edited('shareaza/House.cpp', '\tFits();', '', old), 'call:Fits', old)
        # another file's function of that name is not it
        old = self.edited('shareaza/Door.cpp', 'SetColour(', 'Fits();\n\tSetColour(', old)
        self.assertNothing(self.edited('shareaza/Door.cpp', 'Fits();\n', '', old), old)

    def test_a_function_that_two_classes_define(self):
        old = self.edited('shareaza/House.cpp', 'void CHouse::Leave()', 'void CHouse::OpenDoor()')
        self.assertListed(self.edited('shareaza/House.cpp', 'm_pDoor->OpenDoor( 1 )', 'Rest()', old),
                          'Lost, unsure', '`call:OpenDoor`', old)

    def test_a_function_that_four_classes_define_is_not_followed(self):
        many = ''.join(f'void C{i}::OpenDoor()\n{{\n}}\n' for i in range(3))
        old = self.edited('shareaza/House.cpp', 'void CHouse::Leave()', many + 'void CHouse::Leave()')
        self.assertNothing(self.edited('shareaza/House.cpp', 'm_pDoor->OpenDoor( 1 )', 'Rest()', old), old)

    # Text that is no change

    def test_space_and_comments_are_no_change(self):
        self.assertNothing(self.edited('shareaza/Door.cpp', 'Take( nCount );', 'Take(  nCount );  // Gate::MayPass( 1 )'))

    def test_new_uses_are_no_report(self):
        self.assertNothing(self.edited('shareaza/House.cpp', 'Rest();', 'Gate::MayPass( 3 );'))

    # intended.tsv

    def test_a_lost_use_recorded_as_intended(self):
        row = '# name\tbefore\tafter\nPlainRule\t1\t0\n'
        new = self.edited('shareaza/Door.cpp', 'PlainRule( 1 )', '1', fixture(intended=row))
        self.assertListed(new, 'Lost, and recorded as intended', '`PlainRule`, 1 to 0 in all')

    def test_a_record_covers_only_the_numbers_it_names(self):
        new = self.edited('shareaza/House.cpp', 'Gate::MayPass( 1 )', 'true', fixture(intended='Gate::MayPass\t3\t2\n'))
        self.assertFalse(self.compare(new)[1])
        new = self.edited('shareaza/House.cpp', 'Gate::MayPass( 2 )', 'true', new)
        self.assertLost(new, 'Gate::MayPass')

    def test_a_record_that_the_base_has_does_nothing(self):
        old = fixture(intended='PlainRule\t1\t0\n')
        new = self.edited('shareaza/Door.cpp', 'PlainRule( 1 )', '1', old)
        self.assertLost(new, 'PlainRule', old)
        new[wiring.INTENDED] *= 2
        self.assertFalse(self.compare(new, old)[1])

    # texts.tsv

    def test_a_required_text(self):
        rows = '# comment\n2\tHouse.cpp\tif ( Gate::MayPass(\n1\tDoor.cpp\t_T("a label")\n'
        self.assertNothing(fixture(texts=rows))
        for path, old in (('House.cpp', 'if ( Gate::MayPass( 2 ) )'), ('Door.cpp', 'a label')):
            with self.subTest(path):
                summary, failed = self.compare(self.edited('shareaza/' + path, old, '', fixture(texts=rows)))
                self.assertTrue(failed)
                self.assertIn(f'- `{path}`: ', summary)

    def test_a_required_text_left_only_in_a_comment(self):
        new = self.edited('shareaza/House.cpp', 'Rest();', '// Rest();', fixture(texts='1\tHouse.cpp\tRest();\n'))
        self.assertTrue(self.compare(new)[1])

    def test_a_forbidden_text(self):
        files = fixture(texts='00\tHouse.cpp\tRunAway(\n')
        self.assertNothing(files)
        summary, failed = self.compare(self.edited('shareaza/House.cpp', 'Rest();', 'RunAway( 1 );', files))
        self.assertTrue(failed)
        self.assertIn('`House.cpp`: 1 of ``RunAway(``, want none', summary)

    def test_the_spaces_of_a_required_text(self):
        files = fixture(texts='1\tDoor.cpp\t"a label"\n')
        self.assertTrue(self.compare(self.edited('shareaza/Door.cpp', 'a label', 'alabel', files))[1])

    def test_an_include_in_a_comment_or_a_table_is_no_test(self):
        files = self.edited('tests/gate/test_gate.cpp', 'int main', '/*\n#include "Door.h"\n*/\nint main',
                            fixture(texts='#include "Door.h"\n'))
        self.assertNothing(files)

    def test_a_short_name_is_followed_to_its_callers(self):
        old = self.edited('shareaza/Door.cpp', 'CDoor::Paint()', 'CDoor::Ink()')
        old = self.edited('shareaza/House.cpp', 'Rest();', 'm_pDoor->Ink();', old)
        self.assertLost(self.edited('shareaza/House.cpp', 'm_pDoor->Ink();', '', old), 'call:Ink', old)

    def test_a_malformed_row(self):
        for files in (fixture(texts='1\tDor.cpp\ty\n'), fixture(texts='1\tDoor.cpp\n'), fixture(texts='x\tDoor.cpp\ty\n'), fixture(intended='A\t1\tb\n')):
            with self.assertRaises(wiring.WiringError):
                self.compare(files)

    def test_a_base_without_tested_headers(self):
        old = fixture()
        del old['tests/gate/test_gate.cpp']
        with self.assertRaises(wiring.WiringError):
            self.compare(fixture(), old)


class CommandTest(unittest.TestCase):

    def run_in(self, folder, *args):
        script = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'wiring.py')
        return subprocess.run([sys.executable, '-I', script, *args], cwd=folder, capture_output=True, text=True)

    def test_a_revision_against_the_working_directory(self):
        with tempfile.TemporaryDirectory() as folder:
            for path, text in fixture().items():
                os.makedirs(os.path.dirname(os.path.join(folder, path)), exist_ok=True)
                with open(os.path.join(folder, path), 'w', encoding='utf-8') as f:
                    f.write(text)
            git = ['git', '-C', folder, '-c', 'user.name=t', '-c', 'user.email=t@example.com', '-c', 'commit.gpgsign=false']
            subprocess.run(git + ['init', '-q'], check=True)
            subprocess.run(git + ['add', '-A'], check=True)
            subprocess.run(git + ['commit', '-q', '-m', 'fixture'], check=True)

            same = self.run_in(folder, '--base', 'HEAD')
            self.assertEqual(same.returncode, 0, same.stderr)

            with open(os.path.join(folder, 'shareaza/Door.cpp'), 'w', encoding='utf-8') as f:
                f.write(DOOR.replace('PlainRule( 1 )', '1'))
            lost = self.run_in(folder, '--base', 'HEAD')
            self.assertEqual(lost.returncode, 1, lost.stderr)
            self.assertIn('`PlainRule`, 1 to 0 in all', lost.stdout)

            wrong = self.run_in(folder, '--base', 'no-such-revision')
            self.assertEqual((wrong.returncode, wrong.stdout), (2, ''))
            self.assertIn('no-such-revision', wrong.stderr)


if __name__ == '__main__':
    unittest.main()
