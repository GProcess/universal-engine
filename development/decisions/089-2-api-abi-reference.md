# Task 089.2 — API and ABI reference navigation

Status: candidate increment, qualification pending.

Base faaaee2af43f8b6d35f95f2c763c7ea310b0b475. [Approved M08 plan](m08-task-plan.md).
[PR 107 qualified and integrated](https://github.com/GProcess/universal-engine/pull/107#issuecomment-8066291047).
The reference increment was prepared at 82381d4f98e1b4bad081354d57d9aabee913395d
(commit deb82cbb290519c9b68ca1c62b12c1f7397b2ee7). The exact quickstart prefix from
integrated main and reference suffix from the prepared commit have
been reconciled without overlap; neither change is lost.

Extend the existing installed public-source-contract inventory rather
than introducing a second competing API catalog. Map every one of
the 84 non-detail public C++ include paths to a mechanism-specific
installed guide, retaining the existing supported families, boundaries
and order. Verified exact path equality with the nontruncated Git tree
and checked all linked guide names against the explicit SDK installation
list (or the existing Public Interface heading).

Read all four actual public C ABI headers at the pinned base.
The new entry-point index contains exactly the ten exported declarations,
their ten function pointer typedefs, the distinct host effect callback
typedef, the four interface-specific data layouts, scope, status, bounds
and lifetime rules. Cross-check against the base ABI, activation,
publication and lifetime mechanism documentation. No change to source
contracts, binary layout, protocol, dependencies, tests, CI policy,
installation membership or release version. Existing wire/schema
evolution guidance remains authoritative.

The index links to canonical signatures and behavioral references;
it does not claim that every public C++ member or overload has been
individually reviewed. Continue the member-level reference audit and
address demonstrated gaps, then qualify the complete installed journey.
The 089.1 visual gate is still open; no new rendering claimed.

The prerequisite quickstart qualification is complete. Preserve both
changes and the prepared branch without force-updating or deleting it.
Full PR qualification and independent archive audit remain mandatory.
No release authorization.
