# GitHub Actions setup

The [workflow](../.github/workflows/ci.yml) runs x86 host tests when a
pull request or push to main changes source files, build scripts or test
inputs. Documentation-only and workflow-only changes skip CI. Manual
runs bypass the path filter. Only the main branch of the original
repository can use the private build dependencies.

## Build environment

Create a GitHub Actions environment named `build-dependencies` and
restrict deployments to `main`. Configure these environment secrets.

| Secret | Value |
|---|---|
| `VC6_DEPLOY_KEY` | Private half of a dedicated read-only SSH deploy key registered on the organization's VC6-SP6 repository |
| `ATI_SDK_DEPLOY_KEY` | Private half of a separate read-only SSH deploy key registered on the organization's ATI-SDK repository |

The VC6 job checks out both dependencies at the commits specified in
the workflow. It verifies both file manifests before building the
libraries and linking the example with each runtime.

## Releases

Run the workflow manually on main to test the build and inspect the
`CIFCore-x86` artifact. Manual runs do not publish releases.

Set the repository variable `ENABLE_VC6_BUILDS` to `true` to run the
VC6 job on pushes to main that match the path filter. After both jobs pass, the release job
publishes the two libraries and public headers in a ZIP with a separate
`SHA256SUMS.txt` file. The release tag includes the run number and
the first eight characters of the commit ID.
