# Only used for a hosted, disposable, positive policy test. These are not
# production provenance inputs or approval of a normal build.
file(SHA256 "${NATIVE}" native)
file(SHA256 "${EXTERNAL}" external)
file(WRITE "${OUTPUT}" "#pragma once\n#define UE_CAPACITY_NATIVE_SHA256 \"${native}\"\n#define UE_CAPACITY_EXTERNAL_SHA256 \"${external}\"\n#define UE_CAPACITY_APPROVAL \"hosted-policy-test\"\n#define UE_CAPACITY_ALLOW_RECEIPT 1\n")
