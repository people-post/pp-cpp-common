#!/usr/bin/env bash
# scripts/check_third_party_notices.py on a small fixture repository: each case starts from a fixture that passes,
# changes one thing, and expects the check to pass or to fail saying what is wrong.
#
#   ./tests/scripts/check_third_party_notices_test.sh
set -u
S="$(cd "$(dirname "$0")/../.." && pwd)/scripts/check_third_party_notices.py"
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
failed=0
fixture() {
  T=$(mktemp -d "$WORK/fx.XXXX"); cd $T; git init -q; mkdir -p scripts third_party/foo cmake
  cp $S scripts/
  printf 'Foo licence\nline 2\n' > third_party/foo/LICENSE; echo x > third_party/foo/a.c
  cat > third_party/UPSTREAM.json <<'EOF'
{"foo": {"version": "1.2", "spdx": "MIT", "shipped": true, "licence_files": ["third_party/foo/LICENSE"]},
 "gt": {"name": "GT", "tag": "v9", "spdx": "BSD-3-Clause", "shipped": false, "fetched_in": ["cmake/x.cmake"]}}
EOF
  printf 'FetchContent_Declare(gt\n  GIT_REPOSITORY https://github.com/x/gt.git\n  GIT_TAG v9\n)\nFetchContent_Declare(ppthing GIT_REPOSITORY https://github.com/people-post/a GIT_TAG v1)\n' > cmake/x.cmake
  cat > THIRD_PARTY_NOTICES.md <<'EOF'
# notices

## Shipped

### foo

- **Version:** 1.2
- **Source:** x
- **Licence:** `MIT`
- **In this repository:** `third_party/foo`
- **Changed by pp:** no

#### `third_party/foo/LICENSE`

```text
Foo licence
line 2
```

## Build and test only

### GT

- **Version:** v9
- **Source:** x
- **Licence:** `BSD-3-Clause`
- **In this repository:** `cmake/x.cmake`
- **Changed by pp:** no
EOF
  git add -A
}
# case_ <name> <expected text in the output; "ok" for a pass> <change>
case_() {
  local name=$1 want=$2 change=$3
  fixture
  eval "$change"
  git add -A 2>/dev/null
  out=$(python3 scripts/check_third_party_notices.py 2>&1)
  rc=$?
  cd "$WORK"
  if [[ "$want" == ok ]]; then [[ $rc -eq 0 ]] && ok=1 || ok=0; else [[ $rc -ne 0 && "$out" == *"$want"* ]] && ok=1 || ok=0; fi
  if [[ $ok -eq 1 ]]; then echo "ok   $name"; else echo "FAIL $name (exit $rc, wanted: $want):"; echo "$out"; failed=1; fi
}
case_ "a repository in step passes" ok true
case_ "a licence text edited" "differs from the file" "sed -i 's/line 2/line two/' third_party/foo/LICENSE"
case_ "a licence that disagrees" "the notices say licence" "sed -i 's/MIT/Apache-2.0/' THIRD_PARTY_NOTICES.md"
case_ "a section in the wrong part" "belongs under '## Build and test only'" "sed -i 's/\"shipped\": true/\"shipped\": false/' third_party/UPSTREAM.json"
case_ "a fetch moved to another tag" "fetches gt at v10" "sed -i 's/GIT_TAG v9/GIT_TAG v10/' cmake/x.cmake"
case_ "a new folder in third_party/" "third_party/bar/ is vendored" "mkdir third_party/bar; echo y > third_party/bar/b.c"
case_ "a vendor/ folder elsewhere" "src/vendor/baz/ is vendored" "mkdir -p src/vendor/baz; echo y > src/vendor/baz/c.c"
case_ "a version moved" "UPSTREAM.json '1.3'" "sed -i 's/\"version\": \"1.2\"/\"version\": \"1.3\"/' third_party/UPSTREAM.json"
case_ "a section gone" "has no section '### GT'" "python3 -c \"p='THIRD_PARTY_NOTICES.md'; s=open(p).read(); open(p, 'w').write(s.split('## Build')[0])\""
case_ "a section for nothing" "is no component in UPSTREAM.json" "printf '\\n### Old\\n' >> THIRD_PARTY_NOTICES.md"
case_ "a component both vendored and fetched passes" ok "mkdir gt; echo z > gt/g.c; python3 -c \"import json; p='third_party/UPSTREAM.json'; d=json.load(open(p)); d['gt']['path']='gt'; json.dump(d, open(p, 'w')); p='THIRD_PARTY_NOTICES.md'; s=open(p).read(); open(p, 'w').write(s.replace('\\\`cmake/x.cmake\\\`', '\\\`gt\\\`'))\""
case_ "a vendored and fetched component is placed by its path" "the notices say it sits at" "mkdir gt; echo z > gt/g.c; python3 -c \"import json; p='third_party/UPSTREAM.json'; d=json.load(open(p)); d['gt']['path']='gt'; json.dump(d, open(p, 'w'))\""
case_ "a quoted line range passes" ok "printf '/*\\n * Copyright X\\n * Permission granted.\\n */\\nint x;\\n' > third_party/foo/a.c; python3 -c \"import json; p='third_party/UPSTREAM.json'; d=json.load(open(p)); d['foo']['licence_files'].append('third_party/foo/a.c:2-3'); json.dump(d, open(p, 'w')); p='THIRD_PARTY_NOTICES.md'; s=open(p).read(); open(p, 'w').write(s.replace('line 2\\n\\x60\\x60\\x60\\n', 'line 2\\n\\x60\\x60\\x60\\n\\n#### \\x60third_party/foo/a.c:2-3\\x60\\n\\n\\x60\\x60\\x60text\\n * Copyright X\\n * Permission granted.\\n\\x60\\x60\\x60\\n', 1))\""
case_ "a quoted line range that moved" "differs from the file" "printf '/*\\n * Copyright Y\\n * Permission granted.\\n */\\n' > third_party/foo/a.c; python3 -c \"import json; p='third_party/UPSTREAM.json'; d=json.load(open(p)); d['foo']['licence_files'].append('third_party/foo/a.c:2-3'); json.dump(d, open(p, 'w')); p='THIRD_PARTY_NOTICES.md'; s=open(p).read(); open(p, 'w').write(s.replace('line 2\\n\\x60\\x60\\x60\\n', 'line 2\\n\\x60\\x60\\x60\\n\\n#### \\x60third_party/foo/a.c:2-3\\x60\\n\\n\\x60\\x60\\x60text\\n * Copyright X\\n * Permission granted.\\n\\x60\\x60\\x60\\n', 1))\""
case_ "no notices file" "is missing" "rm THIRD_PARTY_NOTICES.md"
case_ "a repository that carries nothing passes" ok "rm -rf third_party cmake; printf '# n\\n\\nNone.\\n' > THIRD_PARTY_NOTICES.md"
exit $failed
