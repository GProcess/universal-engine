# Task 111 — Local control

The maintainer [approved LC-111-01 A, LC-111-02 A and LC-111-03 A](https://github.com/GProcess/universal-engine/pull/153#issuecomment-8223646977)
after [Task 110 closure](https://github.com/GProcess/universal-engine/pull/153#issuecomment-8223567284).
The [alternatives](https://github.com/GProcess/universal-engine/pull/153#issuecomment-8223586303)
remain outside this increment. Base main `5753d3c0c9b996b18f4fe6e9819bcdd72fdfb8f3`.
Keep 1.2.0, the optional host and the [existing local profile](../../docs/local-multi-instance.md).

## Trust and lifetime

An explicitly trusted same-user launcher starts the optional host in
`local-control` mode and an independent `local-request` process. Each receives
one private duplex endpoint via LaunchWithEndpoint. No standard input,
persistent key, network route, system discovery, broker or new public API.
A numeric endpoint token only identifies an inherited resource. The launcher
must control executable identity, imports, inheritance and all provisioning.
The profile cannot protect against a compromised trusted process or stolen key.

The server waits on its owner channel with no listener while idle. Only one
pairing may proceed, regardless of work occupancy. The first request byte
starts a 60-second monotonic budget on each side including bootstrap,
one-shot rendezvous, authentication and one invocation through peer reply.
Each attempt consumes its listener, descriptors, key and grants. Returning
the local receipt to the launcher has a separate two-second bound and
cannot initiate work. A lost trusted bootstrap or invalid provisioning
ends that role with a generic failure. A peer refusal can be followed by
a freshly provisioned pairing. No automatic reconnect or replay.

## Private launcher sequence

The [independent process trial](../../tests/HostControlTests.cpp) demonstrates
the following fixed-size transfers. The launcher holds separate channels
to the server and client. It must keep the server channel away from peers.

1. Send each role two octets. The first selects status (1), drain (2) or
   stop (3). The second is the independently chosen server permission
   (0 denies all, 1–3 allow only that operation). Send zero to the client.
2. Collect one 80-byte publication from each role. Check the launched
   process ID and role (logical ID starts with 1 for server or 2 for
   client, remaining bytes zero). Pin both fresh incarnations. Forward
   each exact peer publication followed by the same fresh, nonzero
   32-byte random pairwise secret to the corresponding private channel.
3. After successful authentication and on invocation, the server asks
   its launcher for a final decision with bytes 3 and the operation.
   Reply with the same operation to retain the original permission or
   zero to revoke. A different reply cannot expand permissions.
4. Read the two-byte receipt on each channel. First byte 0 means no
   dispatch, 1 means confirmed, 2 means indeterminate. The second is
   zero except for confirmed client status (twice the foreground state
   ordinal plus the active bit). Missing confirmation after possible
   dispatch leaves the outcome uncertain. Exit success reports receipt
   delivery, including an explicit refusal. It does not imply authorization.

The exact versioned scalar contract is selected before authentication.
All three take only zero. The server binds a single protected effect and
an expiring non-delegable authority to that operation. Local peer policy
runs at admission, authentication and invocation. The effect checks the
current permission and deadline under the same lock as revocation.
Neither drain nor stop discloses status. Both acknowledge a request,
never a termination guarantee. The controlled demonstration is idle
between commands. Active work and escalation are exercised separately
at the same effect gate with a deterministic barrier.

## Qualification boundary

Check native Windows and Linux two-process success, denial, distinct
permissions, withdrawal, wrong key, contract, PID and incarnation,
fresh restart, consumed endpoints, partial provisioning, lost controller
receipt and cleanup. Exercise contention, expiry, cooperative stop and
redaction. Compare direct snapshot and permission-checked status in
separate allocation and timing roles. This measures the in-process gate.
It excludes bootstrap, authentication, process costs and transport.
Retain existing local session failure tests, complete integration gates
and independent distribution audits. Service deployment, checkpointing,
real cross-host qualification and publication remain separate.
