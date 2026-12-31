// Tests UpdateCheckRule: who is asked about the update check, when a check is due, and which
// copies Scoop installed. The expected answers are written out from the behaviour that the
// issue lists (#316), not computed.

#include "UpdateCheckRule.h"

#include <cstdio>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( ! bOK )
	{
		++g_nFailed;
		std::printf( "FAIL: %s\n", pszWhat );
	}
}

int main()
{
	using namespace UpdateCheckRule;

	// IsAnswered( first run, check on, answered before )
	Check( IsAnswered( true, true, false ), "a new user is not asked" );
	Check( IsAnswered( false, true, false ), "a user with the check on is not asked" );
	Check( ! IsAnswered( false, false, false ), "a user with the check off is asked" );
	Check( IsAnswered( false, false, true ), "an answer is kept" );
	Check( IsAnswered( false, true, true ), "an answer is kept with the check on" );

	// ShouldAsk( check on, answered, Scoop )
	Check( ShouldAsk( false, false, false ), "off and not answered: ask" );
	Check( ! ShouldAsk( false, true, false ), "off after an answer: do not ask" );
	Check( ! ShouldAsk( true, false, false ), "on: do not ask" );
	Check( ! ShouldAsk( false, false, true ), "Scoop: do not ask" );

	// IsDue( check on, asked for by the user, Scoop, next check, now )
	const unsigned long NOW = 1000000ul;
	Check( IsDue( true, false, false, 0, NOW ), "on, no check yet: due" );
	Check( IsDue( true, false, false, NOW, NOW ), "on, the time has come: due" );
	Check( ! IsDue( true, false, false, NOW + 1, NOW ), "on, too early: not due" );
	Check( ! IsDue( true, false, false, 0xFFFFFFFFul, NOW ), "on, never: not due" );
	Check( ! IsDue( true, false, false, 0xFFFFFFFFul, 0xFFFFFFFFul ), "on, never, at the last second: not due" );
	Check( ! IsDue( false, false, false, 0, NOW ), "off: not due" );
	Check( ! IsDue( true, false, true, 0, NOW ), "on, Scoop: not due" );
	Check( IsDue( false, true, false, NOW + 1, NOW ), "off, asked for by the user: due" );
	Check( IsDue( true, true, false, 0xFFFFFFFFul, NOW ), "never, asked for by the user: due" );
	Check( IsDue( false, true, true, NOW + 1, NOW ), "Scoop, asked for by the user: due" );

	// IsScoop( scoop-install.json there, manifest.json there, install.json there )
	Check( IsScoop( true, false, false ), "scoop-install.json: Scoop" );
	Check( IsScoop( false, true, true ), "both files of an older Scoop: Scoop" );
	Check( ! IsScoop( false, true, false ), "only manifest.json: not Scoop" );
	Check( ! IsScoop( false, false, true ), "only install.json: not Scoop" );
	Check( ! IsScoop( false, false, false ), "no file: not Scoop" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
