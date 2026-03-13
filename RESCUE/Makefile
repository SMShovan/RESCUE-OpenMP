# RESCUE Framework Makefile
# Uses MOSPOpenMP modules for MOSP computation.

CXX      := $(shell which g++-15 2>/dev/null || echo g++)
CXXFLAGS := -std=c++17 -Wall -Wextra -O2

# Include paths: RESCUE headers + MOSPOpenMP headers
RESCUE_DIR := .
MOSP_DIR   := ..
INCLUDES   := -I$(RESCUE_DIR)/headers -I$(MOSP_DIR)/headers

SRCDIR   := src
BINDIR   := bin
BUILDDIR := build

APP := $(BINDIR)/rescue

# RESCUE sources
RESCUE_SRCS := $(SRCDIR)/main.cpp \
               $(SRCDIR)/rescueGraph.cpp \
               $(SRCDIR)/rescuePipeline.cpp

# MOSPOpenMP sources we link against (from parent project)
MOSP_SRCS := $(MOSP_DIR)/src/Dijkstra.cpp \
             $(MOSP_DIR)/src/read.cpp \
             $(MOSP_DIR)/src/parallelSOSPUpdate.cpp \
             $(MOSP_DIR)/src/parallelCombinedGraph.cpp \
             $(MOSP_DIR)/src/updateGraphCSR.cpp \
             $(MOSP_DIR)/src/generateChangedEdges.cpp \
             $(MOSP_DIR)/src/generateGraphCSR.cpp \
             $(MOSP_DIR)/src/generateGraph.cpp \
             $(MOSP_DIR)/src/sequentialSOSPUpdate.cpp

# Build object files in BUILDDIR
RESCUE_OBJS := $(RESCUE_SRCS:$(SRCDIR)/%.cpp=$(BUILDDIR)/%.o)
MOSP_OBJS   := $(patsubst $(MOSP_DIR)/src/%.cpp,$(BUILDDIR)/mosp_%.o,$(MOSP_SRCS))

ALL_OBJS := $(RESCUE_OBJS) $(MOSP_OBJS)

# Files that need OpenMP
OMP_SRCS := parallelSOSPUpdate parallelCombinedGraph

.PHONY: all clean run

all: $(APP)

$(BINDIR) $(BUILDDIR):
	@mkdir -p $@

# --- Link ---
$(APP): $(ALL_OBJS) | $(BINDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -fopenmp -o $@ $^

# --- RESCUE object files ---
$(BUILDDIR)/%.o: $(SRCDIR)/%.cpp | $(BUILDDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $<

# --- MOSPOpenMP object files (with OpenMP for parallel modules) ---
$(BUILDDIR)/mosp_parallelSOSPUpdate.o: $(MOSP_DIR)/src/parallelSOSPUpdate.cpp | $(BUILDDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -fopenmp -c -o $@ $<

$(BUILDDIR)/mosp_parallelCombinedGraph.o: $(MOSP_DIR)/src/parallelCombinedGraph.cpp | $(BUILDDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -fopenmp -c -o $@ $<

$(BUILDDIR)/mosp_%.o: $(MOSP_DIR)/src/%.cpp | $(BUILDDIR)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c -o $@ $<

clean:
	rm -rf $(BINDIR) $(BUILDDIR)

run: $(APP)
	cd data/San_Francisco && ../../$(APP) -g road_network.csv -s 0
