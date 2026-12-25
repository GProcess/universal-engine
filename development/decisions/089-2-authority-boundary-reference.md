# Task 089.2 — Authority and local boundary reference

Status: candidate increment; qualification pending.

Follows [fundamental reference](089-2-fundamental-reference.md).
Reviewed the public declarations and corresponding mechanism guides:

| Header | Exact Git blob |
| --- | --- |
| ue/authority/AuthorityGrant.hpp | 5b306997bbe1551b3aa801a7f8a321d8eae6e88f |
| ue/authority/EffectBindings.hpp | 39ea871888670119f2da57c7c05699498e9fe78c |
| ue/authority/FileReadAccess.hpp | bd126d60aafb754a8843e13b7c26a327497c6bd9 |
| ue/authority/ProtectedOperation.hpp | f6234a00bf3f99e9ab5c4c7f3820689674e193bd |
| ue/boundary/Frame.hpp | cc3443bd7a93658f0fee747f5a8fd0e27c445d02 |
| ue/boundary/FramedEndpoint.hpp | 8343c3a23c713109be6852d68384c78a01bc4722 |
| ue/boundary/LocalEndpoint.hpp | 11b3cde6e298571812cdb5ec192b75111fd3b720 |

Read FileReadAccess.cpp (1af5ef346d21de4884c51656d346dda131ce0e9f)
and ReadUpTo.cpp (8e5dfc6563b391631fcb517253bd5c8a83481c92) to
ground native file results. Added public member references, value
and error boundaries, exact borrowed/owned lifetimes, observable
versus operational authority, native adoption and framed failure
semantics. No new public contract or capability. Existing code
examples and diagrams preserved byte for byte in these four guides.
The cumulative member-reference increment covers 11 of the 84
public C++ header families; retain the remaining review, visual
and installed journey gates. No new execution or rendering claimed.
The CI policy qualification must close before opening the cumulative
documentation candidate. No release authorization.
