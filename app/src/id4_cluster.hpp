// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#ifndef ID4_CLUSTER_HPP
#define ID4_CLUSTER_HPP
namespace nbt {
// `nbt-aad --id4-cluster`: Android Auto's directions in the instrument cluster (6WA or 6WB), a process of its own.
int runId4ClusterCommand(int argc, char** argv);
}
#endif
