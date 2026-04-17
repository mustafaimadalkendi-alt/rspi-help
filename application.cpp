     popMatrix();
/*
* real time image dithering: https://github.com/deeptronix/dithering_halftoning
 */

#include "Umfeld.h"
#include "PShader.h"
#include "ShaderSource.h"
#include "shaders/ShaderSourceBayerDither.h"
#include "audio/Sampler.h"
#include "UmfeldImGui.h"
#include <iostream>
#include <vector>
#include <sstream>
#include <string>
#include <cmath>
#include <fstream>
#include "nlohmann/json.hpp"

#include <filesystem>
#include <algorithm>

namespace fs = std::filesystem;

using namespace umfeld;

PShader* source_bayer_dither_shader;
PImage*  umfeld_image;
bool     enable_shader = true;

Sampler* blip_sampler;
bool blipLoopActive = false; // track if typing loop is currently playing

Sampler* bgm_sampler;
bool bgm_playing = false;

// ImGui and editor state
UmfeldImGui* imgui = nullptr;
int editingNode = 0;
bool imguiStyleInitialized = false; // Flag to apply styling once

// Mode toggle
bool isEditingMode = true; // true = editing mode (show editor UI), false = playing mode (hide editor UI)

// Playing mode intro screen state
bool showIntroScreen = true; // show intro when in playing mode
const float introButtonWidth = 200.0f;
const float introButtonHeight = 60.0f;
const float arrowButtonSize = 40.0f;
const float arrowButtonSpacing = 80.0f;

// Native text input state
enum class TextInputMode {
    NONE,
    SPEAKER,
    DIALOGUE,
    CHOICE_LABEL
};

TextInputMode currentTextInputMode = TextInputMode::NONE;
std::string textInputBuffer = "";
int textInputChoiceIndex = -1; // which choice is being edited
bool textInputActive = false;
float textInputX = 0.0f, textInputY = 0.0f;
float textInputWidth = 300.0f, textInputHeight = 30.0f;
int textInputCursorStartTime = 0; // for blinking cursor effect

// New image transition state
PImage* currentImage = nullptr;     // currently visible image
PImage* nextImage = nullptr;        // target image for transition
int     imageTransitionStartMs = 0;  // millis when transition started
int     imageTransitionDurationMs = 600; // default duration
bool    isImageTransitioning = false;
// Track file paths for current/next images so we can avoid redundant loads
std::string currentImagePath = "";
std::string nextImagePath = "";

// Available files for dropdowns
std::vector<std::string> availableImages = {""};
std::vector<std::string> availableBgms = {""};

// Dialogue model (multiple nodes)
struct Choice {
    std::string label;
    int targetBranchIndex;
};

struct DialogueNode {
    int branchIndex;
    std::string speaker;
    std::string text;
    std::vector<Choice> choices; // optional branching choices
    // Optional image path to load when this node becomes active (empty = no change)
    std::string imagePath;
    // Optional per-node transition duration (ms); default 600ms
    int imageTransitionMs = 1200;
    // Optional BGM path to load when this node becomes active (empty = no change)
    std::string bgmPath;
};

struct Story {
    std::string storyName;
    std::vector<DialogueNode> nodes;
};

// Simple rectangle helper for click testing
struct RectF {
    float x, y, w, h;
    bool contains(float px, float py) const {
        return px >= x && px <= x + w && py >= y && py <= y + h;
    }
};

std::vector<DialogueNode> nodes;
std::vector<Story> stories;
int currentStoryIndex = 0; // which story is being displayed/edited

// Helper function to rebuild the global nodes vector from stories
void rebuildGlobalNodes() {
    nodes.clear();
    if (!stories.empty()) {
        for (const auto& story : stories) {
            for (const auto& node : story.nodes) {
                nodes.push_back(node);
            }
        }
    }
}

// Helper function to rebuild the global nodes vector for only the current story
void rebuildNodesForCurrentStory() {
    nodes.clear();
    if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
        for (const auto& node : stories[currentStoryIndex].nodes) {
            nodes.push_back(node);
        }
    }
}

// Load dialogue nodes from JSON file
std::vector<DialogueNode> loadDialogueNodes(const std::string& filename) {
    std::vector<DialogueNode> loadedNodes;
    stories.clear();
    currentStoryIndex = 0;

    std::ifstream file(filename);
    if (!file.is_open()) {
        std::cout << "Error: Could not open dialogue file: " << filename << std::endl;
        return loadedNodes; // return empty if can't open
    }
    nlohmann::json j;
    file >> j;

    // Check if the JSON is an array of stories (new format) or flat array of nodes (old format)
    if (j.is_array() && !j.empty() && j[0].contains("storyName")) {
        // New format: array of stories, each with nodes
        for (const auto& story : j) {
            Story s;
            s.storyName = story["storyName"];
            if (story.contains("nodes")) {
                for (const auto& item : story["nodes"]) {
                    DialogueNode node;
                    node.branchIndex = item["branchIndex"];
                    node.speaker = item["speaker"];
                    node.text = item["text"];
                    for (const auto& choice : item["choices"]) {
                        node.choices.push_back({choice["label"], choice["targetBranchIndex"]});
                    }
                    node.imagePath = item["imagePath"];
                    node.imageTransitionMs = item["imageTransitionMs"];
                    node.bgmPath = item["bgmPath"];
                    s.nodes.push_back(node);
                    loadedNodes.push_back(node); // also add to flat list
                }
            }
            stories.push_back(s);
        }
    } else {
        // Old format: flat array of nodes
        for (const auto& item : j) {
            DialogueNode node;
            node.branchIndex = item["branchIndex"];
            node.speaker = item["speaker"];
            node.text = item["text"];
            for (const auto& choice : item["choices"]) {
                node.choices.push_back({choice["label"], choice["targetBranchIndex"]});
            }
            node.imagePath = item["imagePath"];
            node.imageTransitionMs = item["imageTransitionMs"];
            node.bgmPath = item["bgmPath"];
            loadedNodes.push_back(node);
        }
    }
    std::cout << "Loaded " << loadedNodes.size() << " dialogue nodes from " << filename << std::endl;
    if (!stories.empty()) {
        std::cout << "Loaded " << stories.size() << " stories" << std::endl;
        rebuildGlobalNodes(); // sync global nodes with stories
    }
    return loadedNodes;
}

// Save dialogue nodes to JSON file
void saveDialogueNodes(const std::string& filename, const std::vector<DialogueNode>& nodesToSave) {
    nlohmann::json j = nlohmann::json::array();

    // If we have stories, save in story-based format
    if (!stories.empty()) {
        for (const auto& story : stories) {
            nlohmann::json storyJson;
            storyJson["storyName"] = story.storyName;
            storyJson["nodes"] = nlohmann::json::array();

            for (const auto& node : story.nodes) {
                nlohmann::json nodeJson;
                nodeJson["branchIndex"] = node.branchIndex;
                nodeJson["speaker"] = node.speaker;
                nodeJson["text"] = node.text;
                nodeJson["choices"] = nlohmann::json::array();
                for (const auto& choice : node.choices) {
                    nlohmann::json choiceJson;
                    choiceJson["label"] = choice.label;
                    choiceJson["targetBranchIndex"] = choice.targetBranchIndex;
                    nodeJson["choices"].push_back(choiceJson);
                }
                nodeJson["imagePath"] = node.imagePath;
                nodeJson["imageTransitionMs"] = node.imageTransitionMs;
                nodeJson["bgmPath"] = node.bgmPath;
                storyJson["nodes"].push_back(nodeJson);
            }
            j.push_back(storyJson);
        }
    } else {
        // Fall back to flat format if no stories
        for (const auto& node : nodesToSave) {
            nlohmann::json nodeJson;
            nodeJson["branchIndex"] = node.branchIndex;
            nodeJson["speaker"] = node.speaker;
            nodeJson["text"] = node.text;
            nodeJson["choices"] = nlohmann::json::array();
            for (const auto& choice : node.choices) {
                nlohmann::json choiceJson;
                choiceJson["label"] = choice.label;
                choiceJson["targetBranchIndex"] = choice.targetBranchIndex;
                nodeJson["choices"].push_back(choiceJson);
            }
            nodeJson["imagePath"] = node.imagePath;
            nodeJson["imageTransitionMs"] = node.imageTransitionMs;
            nodeJson["bgmPath"] = node.bgmPath;
            j.push_back(nodeJson);
        }
    }

    std::ofstream file(filename);
    if (file.is_open()) {
        file << j.dump(4); // pretty print with 4 spaces
    }
}

int currentNode = 0;
int currentBranch = -1; // active branch id; when set, advancing stays inside this branch
// Cached indices of nodes that belong to the active branch (in order)
std::vector<int> currentBranchNodes;
int currentBranchPos = -1; // index into currentBranchNodes for currentNode

// Keep the current choice button rectangles so mousePressed can detect clicks
std::vector<RectF> currentChoiceRects;

// Store the dialogue box rectangle for click detection
RectF dialogueBoxRect;

// Story navigation rectangles for intro screen
RectF leftArrowRect;
RectF rightArrowRect;

// --------------------------------------------------
// Typewriter state (simple)
// --------------------------------------------------
std::string visibleText = "";
int textIndex = 0;
bool isTyping = false;
int textIntervalMs = 50; // milliseconds per character (slower for readability)
int lastTextTime = 0;

void startTyping() {
    visibleText.clear();
    textIndex = 0;
    // show the first character immediately
    lastTextTime = millis() - textIntervalMs;
    isTyping = true;

    // Start the blip sound looping
    if (blip_sampler) {
        blip_sampler->rewind();
        blip_sampler->set_looping();
        blip_sampler->play();
        blipLoopActive = true;
    }
}

void stopTyping() {
    isTyping = false;

    // Stop the blip loop
    if (blip_sampler && blipLoopActive) {
        blip_sampler->stop();
        blipLoopActive = false;
    }
}

void settings() {
    size(1024, 768);
    audio();
}

// Forward declarations for helper functions used before their definitions
void rebuildCurrentBranchNodes(int branchId);
int findNodeIndexForBranch(int branchId);
int findNextNodeInBranchCached();
float computeImageScale(PImage* img);

// New function: start transitioning to the provided image path over durationMs (ms).
void setTargetImage(const std::string& path, int durationMs) {
    if (path.empty()) return;
    // If the requested path is already current or already queued as next, ignore
    if (!currentImagePath.empty() && path == currentImagePath) return;
    if (!nextImagePath.empty() && path == nextImagePath) return;

    // Load image
    PImage* loaded = loadImage(path);
    if (!loaded) return; // loading failed, ignore

    // If no current image, set immediately
    if (!currentImage) {
        currentImage = loaded;
        currentImagePath = path;
        nextImage = nullptr;
        nextImagePath.clear();
        isImageTransitioning = false;
        imageTransitionStartMs = millis();
        imageTransitionDurationMs = durationMs;
        return;
    }

    // If the loaded image is the same pointer as currentImage, do nothing
    if (loaded == currentImage) {
        nextImage = nullptr;
        nextImagePath.clear();
        isImageTransitioning = false;
        return;
    }

    // Otherwise set as next and begin transition
    nextImage = loaded;
    nextImagePath = path;
    imageTransitionStartMs = millis();
    imageTransitionDurationMs = std::max(1, durationMs);
    isImageTransitioning = true;
}

void setup() {
    source_bayer_dither_shader = loadShader(shader_source_bayer_dither);

    blip_sampler = loadSample("sounds/text-blip_(old).wav");

    // Make the sample play faster
    if (blip_sampler) {
        float sample_rate = blip_sampler->get_sample_rate();
        blip_sampler->resample(sample_rate, sample_rate * 1.5f); // make it 1.5x faster
        blip_sampler->set_amplitude(0.1f); // set volume directly on the sampler
    }

    // Load dialogue nodes from file
    nodes = loadDialogueNodes("../dialogue.json");

    // Rebuild nodes to contain only the current story's nodes
    rebuildNodesForCurrentStory();

    // List available images
    try {
        for (const auto& entry : fs::directory_iterator("data/images/bgs/")) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                std::string ext = fs::path(filename).extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp") {
                    availableImages.push_back("images/bgs/" + filename);
                }
            }
        }
    } catch (...) {
        // ignore if directory not found
    }

    // List available BGMs
    try {
        for (const auto& entry : fs::directory_iterator("data/sounds/bgms/")) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                std::string ext = fs::path(filename).extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (ext == ".wav" || ext == ".mp3" || ext == ".ogg") {
                    availableBgms.push_back("sounds/bgms/" + filename);
                }
            }
        }
    } catch (...) {
        // ignore if directory not found
    }

    // Initialize image and BGM from the first dialogue node
    if (!nodes.empty()) {
        // Load initial image from first node's imagePath
        if (!nodes[0].imagePath.empty()) {
            umfeld_image = loadImage(nodes[0].imagePath);
            currentImagePath = nodes[0].imagePath;
        } else {
            // Fallback if first node has no image
            umfeld_image = loadImage("images/bgs/cafe_lu.png");
            currentImagePath = "images/bgs/cafe_lu.png";
        }

        // Load initial BGM from first node's bgmPath
        if (!nodes[0].bgmPath.empty()) {
            bgm_sampler = loadSample(nodes[0].bgmPath);
        } else {
            // Fallback if first node has no BGM
            bgm_sampler = loadSample(".sounds/bgms/Crystal Clear Loop.mp3");
        }
    } else {
        // Fallback if no nodes loaded
        umfeld_image = loadImage("images/bgs/cafe_lu.png");
        currentImagePath = "images/bgs/cafe_lu.png";
        bgm_sampler = loadSample("sounds/bgms/Crystal Clear Loop.mp3");
    }

    // Start background music if loaded
    if (bgm_sampler) {
        bgm_sampler->set_amplitude(0.05f); // set BGM volume lower than blip
        bgm_sampler->set_looping(); // enable looping
        bgm_sampler->play();
        bgm_playing = true;
    }

    // set initial current image
    currentImage = umfeld_image;

    // start the typewriter for the first node
    startTyping();

    // set initial branch to the branch of the first node
    if (!nodes.empty()) {
        currentBranch = nodes[currentNode].branchIndex;
        // rebuild cached branch list and position
        rebuildCurrentBranchNodes(currentBranch);
        // find position of currentNode inside the branch list
        for (size_t i = 0; i < currentBranchNodes.size(); ++i) {
            if (currentBranchNodes[i] == currentNode) { currentBranchPos = (int)i; break; }
        }
        // If the first node requests a specific image, start that transition now
        if (!nodes[currentNode].imagePath.empty()) {
            setTargetImage(nodes[currentNode].imagePath, nodes[currentNode].imageTransitionMs);
        }
    }

    imgui = new UmfeldImGui();
    register_library(imgui);
}

// Simple word-wrap helper using an estimated character width so it doesn't depend on a loaded PFont.
// This makes wrapping work even when `debug_text()` (internal debug font) is used.
std::vector<std::string> wrapTextEstimate(const std::string& text, float max_width, float text_size) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string word;
    std::string line;

    // updated estimate: slightly narrower average character width to fit more text
    const float char_width_est = text_size * 0.48f; // was 0.55f
    int max_chars = std::max(8, (int)std::floor(max_width / std::max(1.0f, char_width_est)));

    while (iss >> word) {
        if ((int)line.size() + (int)word.size() + (line.empty() ? 0 : 1) <= max_chars) {
            if (!line.empty()) line += ' ';
            line += word;
        } else {
            if (!line.empty()) {
                lines.push_back(line);
            }
            // If single word is longer than max_chars, break the word
            if ((int)word.size() > max_chars) {
                int start = 0;
                while (start < (int)word.size()) {
                    int take = std::min(max_chars, (int)word.size() - start);
                    lines.push_back(word.substr(start, take));
                    start += take;
                }
                line.clear();
            } else {
                line = word;
            }
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

// Simple wrapper that uses a character limit per line (max_chars) and preserves words
std::vector<std::string> wrapTextByChars(const std::string& text, int max_chars) {
    std::vector<std::string> lines;
    std::istringstream iss(text);
    std::string word;
    std::string line;

    while (iss >> word) {
        if ((int)line.size() + (int)word.size() + (line.empty() ? 0 : 1) <= max_chars) {
            if (!line.empty()) line += ' ';
            line += word;
        } else {
            if (!line.empty()) lines.push_back(line);
            if ((int)word.size() > max_chars) {
                int start = 0;
                while (start < (int)word.size()) {
                    int take = std::min(max_chars, (int)word.size() - start);
                    lines.push_back(word.substr(start, take));
                    start += take;
                }
                line.clear();
            } else {
                line = word;
            }
        }
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}

float para_tracking = 1.0f; // global tracking factor (adjustable at runtime)

void draw() {
     background(8, 24, 32);

     // ImGui frame start
     imgui->begin_frame();

     // Apply ImGui styling once (matching application theme)
     if (!imguiStyleInitialized) {
         imguiStyleInitialized = true;
         ImGuiStyle& style = ImGui::GetStyle();

         // Color scheme: Dark teal/blue background with green accents
         // Background colors
         style.Colors[ImGuiCol_WindowBg] = ImVec4(8.0f/255.0f, 24.0f/255.0f, 32.0f/255.0f, 0.95f);
         style.Colors[ImGuiCol_FrameBg] = ImVec4(12.0f/255.0f, 30.0f/255.0f, 40.0f/255.0f, 1.0f);
         style.Colors[ImGuiCol_FrameBgHovered] = ImVec4(20.0f/255.0f, 40.0f/255.0f, 50.0f/255.0f, 1.0f);
         style.Colors[ImGuiCol_FrameBgActive] = ImVec4(25.0f/255.0f, 50.0f/255.0f, 60.0f/255.0f, 1.0f);

         // Button colors (green accent)
         style.Colors[ImGuiCol_Button] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.6f);
         style.Colors[ImGuiCol_ButtonHovered] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.8f);
         style.Colors[ImGuiCol_ButtonActive] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 1.0f);

         // Text colors
         style.Colors[ImGuiCol_Text] = ImVec4(224.0f/255.0f, 248.0f/255.0f, 208.0f/255.0f, 1.0f);
         style.Colors[ImGuiCol_TextDisabled] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.5f);

         // Headers and titles
         style.Colors[ImGuiCol_Header] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.5f);
         style.Colors[ImGuiCol_HeaderHovered] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.7f);
         style.Colors[ImGuiCol_HeaderActive] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 1.0f);

         // Separators and borders
         style.Colors[ImGuiCol_Separator] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.5f);
         style.Colors[ImGuiCol_Border] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 0.4f);

         // Combo and input colors
         style.Colors[ImGuiCol_PopupBg] = ImVec4(8.0f/255.0f, 24.0f/255.0f, 32.0f/255.0f, 0.95f);
         style.Colors[ImGuiCol_SliderGrab] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 1.0f);
         style.Colors[ImGuiCol_SliderGrabActive] = ImVec4(136.0f/255.0f, 192.0f/255.0f, 112.0f/255.0f, 1.0f);
     }

     // Dialogue Editor Window (only show in editing mode)
     if (isEditingMode) {
        ImGui::Begin("Dialogue Editor");

        // Story Navigation Section
        if (!stories.empty()) {
            ImGui::Text("Story Navigation:");
            // Create list of story names for dropdown
            static const char* storyNames[100];
            for (size_t i = 0; i < stories.size() && i < 100; ++i) {
                storyNames[i] = stories[i].storyName.c_str();
            }
            int storyIndex = currentStoryIndex;
            if (ImGui::Combo("Select Story", &storyIndex, storyNames, (int)stories.size())) {
                currentStoryIndex = storyIndex;
                editingNode = 0; // reset to first node in new story
                currentNode = 0;
                if (!stories[currentStoryIndex].nodes.empty()) {
                    currentBranch = stories[currentStoryIndex].nodes[0].branchIndex;
                    rebuildCurrentBranchNodes(currentBranch);
                    currentBranchPos = 0;
                    if (!stories[currentStoryIndex].nodes[0].imagePath.empty()) {
                        setTargetImage(stories[currentStoryIndex].nodes[0].imagePath, stories[currentStoryIndex].nodes[0].imageTransitionMs);
                    }
                    if (!stories[currentStoryIndex].nodes[0].bgmPath.empty()) {
                        if (bgm_sampler) {
                            bgm_sampler->stop();
                            delete bgm_sampler;
                            bgm_sampler = nullptr;
                        }
                        bgm_sampler = loadSample(stories[currentStoryIndex].nodes[0].bgmPath);
                        if (bgm_sampler) {
                            bgm_sampler->set_amplitude(0.05f);
                            bgm_sampler->set_looping();
                            bgm_sampler->play();
                            bgm_playing = true;
                        }
                    }
                    startTyping();
                }
            }
            ImGui::Separator();
        }

        ImGui::Text("Current Node: %d", currentNode);
        if (ImGui::Button("Prev Node")) {
            int maxNodes = (int)nodes.size();
            if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
                maxNodes = stories[currentStoryIndex].nodes.size();
            }
            if (editingNode > 0) {
                editingNode--;
                // Update game view to show this node
                currentNode = editingNode;
                // Get the branch index from current story or global nodes
                if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()
                    && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    currentBranch = stories[currentStoryIndex].nodes[currentNode].branchIndex;
                } else if (currentNode < (int)nodes.size()) {
                    currentBranch = nodes[currentNode].branchIndex;
                }
                rebuildCurrentBranchNodes(currentBranch);
                for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
                    if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
                }
                // Get the node's image and BGM
                const DialogueNode* nodePtr2 = nullptr;
                if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()
                    && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    nodePtr2 = &stories[currentStoryIndex].nodes[editingNode];
                } else if (currentNode < (int)nodes.size()) {
                    nodePtr2 = &nodes[currentNode];
                }
                if (nodePtr2) {
                    if (!nodePtr2->imagePath.empty()) {
                        setTargetImage(nodePtr2->imagePath, nodePtr2->imageTransitionMs);
                    }
                    if (!nodePtr2->bgmPath.empty()) {
                        if (bgm_sampler) {
                            bgm_sampler->stop();
                            delete bgm_sampler;
                            bgm_sampler = nullptr;
                        }
                        bgm_sampler = loadSample(nodePtr2->bgmPath);
                        if (bgm_sampler) {
                            bgm_sampler->set_amplitude(0.05f);
                            bgm_sampler->set_looping();
                            bgm_sampler->play();
                            bgm_playing = true;
                        }
                    }
                }
                startTyping();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Next Node")) {
            int maxNodes = (int)nodes.size();
            if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
                maxNodes = stories[currentStoryIndex].nodes.size();
            }
            if (editingNode < maxNodes - 1) {
                editingNode++;
                // Update game view to show this node
                currentNode = editingNode;
                // Get the branch index from current story or global nodes
                if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()
                    && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    currentBranch = stories[currentStoryIndex].nodes[currentNode].branchIndex;
                } else if (currentNode < (int)nodes.size()) {
                    currentBranch = nodes[currentNode].branchIndex;
                }
                rebuildCurrentBranchNodes(currentBranch);
                for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
                    if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
                }
                // Get the node's image and BGM
                const DialogueNode* nodePtr2 = nullptr;
                if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()
                    && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    nodePtr2 = &stories[currentStoryIndex].nodes[editingNode];
                } else if (currentNode < (int)nodes.size()) {
                    nodePtr2 = &nodes[currentNode];
                }
                if (nodePtr2) {
                    if (!nodePtr2->imagePath.empty()) {
                        setTargetImage(nodePtr2->imagePath, nodePtr2->imageTransitionMs);
                    }
                    if (!nodePtr2->bgmPath.empty()) {
                        if (bgm_sampler) {
                            bgm_sampler->stop();
                            delete bgm_sampler;
                            bgm_sampler = nullptr;
                        }
                        bgm_sampler = loadSample(nodePtr2->bgmPath);
                        if (bgm_sampler) {
                            bgm_sampler->set_amplitude(0.05f);
                            bgm_sampler->set_looping();
                            bgm_sampler->play();
                            bgm_playing = true;
                        }
                    }
                }
                startTyping();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Node After")) {
            // Create new node with default values
            DialogueNode newNode;
            newNode.branchIndex = 0;
            newNode.speaker = "New Speaker";
            newNode.text = "New dialogue text...";
            newNode.imagePath = "";
            newNode.imageTransitionMs = 600;
            newNode.bgmPath = "";

            // Insert after current editing node in the current story
            if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
                // Validate editingNode is within bounds
                if (editingNode >= 0 && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    stories[currentStoryIndex].nodes.insert(
                        stories[currentStoryIndex].nodes.begin() + editingNode + 1,
                        newNode
                    );
                    rebuildGlobalNodes(); // sync global nodes with stories

                    // Switch to the newly added node
                    editingNode++;
                    currentNode = editingNode;
                } else {
                    // If editingNode is invalid, append to end
                    stories[currentStoryIndex].nodes.push_back(newNode);
                    rebuildGlobalNodes();
                    editingNode = (int)stories[currentStoryIndex].nodes.size() - 1;
                    currentNode = editingNode;
                }
            } else if (!nodes.empty() && editingNode >= 0 && editingNode < (int)nodes.size()) {
                nodes.insert(nodes.begin() + editingNode + 1, newNode);
                editingNode++;
                currentNode = editingNode;
            }

            // Update branch and display
            if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()
                && editingNode >= 0 && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                currentBranch = stories[currentStoryIndex].nodes[editingNode].branchIndex;
            } else if (currentNode >= 0 && currentNode < (int)nodes.size()) {
                currentBranch = nodes[currentNode].branchIndex;
            }
            rebuildCurrentBranchNodes(currentBranch);
            for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
                if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
            }
            startTyping();
        }
        ImGui::SameLine();
         if (ImGui::Button("Remove Node")) {
             // Remove current node
             bool removed = false;

             if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
                 if (editingNode >= 0 && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                     // Don't allow removing the last node in a story
                     if (stories[currentStoryIndex].nodes.size() > 1) {
                         stories[currentStoryIndex].nodes.erase(
                             stories[currentStoryIndex].nodes.begin() + editingNode
                         );
                         removed = true;

                         // Adjust editingNode: prefer staying at same index (which now points to next node)
                         // or go to previous if we deleted the last node
                         if (editingNode >= (int)stories[currentStoryIndex].nodes.size()) {
                             editingNode = (int)stories[currentStoryIndex].nodes.size() - 1;
                         }
                     }
                 }
             } else if (!nodes.empty() && editingNode >= 0 && editingNode < (int)nodes.size()) {
                 if (nodes.size() > 1) {
                     nodes.erase(nodes.begin() + editingNode);
                     removed = true;

                     // Adjust editingNode
                     if (editingNode >= (int)nodes.size()) {
                         editingNode = (int)nodes.size() - 1;
                     }
                 }
             }

             if (removed) {
                 rebuildGlobalNodes(); // sync global nodes with stories
             }

             // Update display
             currentNode = editingNode;
             if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()
                 && editingNode >= 0 && editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                 currentBranch = stories[currentStoryIndex].nodes[editingNode].branchIndex;
             } else if (currentNode >= 0 && currentNode < (int)nodes.size()) {
                 currentBranch = nodes[currentNode].branchIndex;
             }
             rebuildCurrentBranchNodes(currentBranch);
             for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
                 if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
             }
             startTyping();
         }
        if (!nodes.empty() && editingNode >= 0 && editingNode < (int)nodes.size()) {
            // Get reference to the current node
            DialogueNode* nodePtr = nullptr;
            if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
                if (editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    nodePtr = &stories[currentStoryIndex].nodes[editingNode];
                }
            }
            if (!nodePtr && editingNode < (int)nodes.size()) {
                nodePtr = &nodes[editingNode];
            }

            if (nodePtr) {
                DialogueNode& node = *nodePtr;
            ImGui::InputInt("Branch Index", &node.branchIndex);

            // Speaker - native text input button
            if (ImGui::Button("Edit Speaker")) {
                currentTextInputMode = TextInputMode::SPEAKER;
                textInputBuffer = node.speaker;
                textInputActive = true;
                textInputCursorStartTime = millis();
                textInputX = 400.0f;
                textInputY = 150.0f;
                textInputWidth = 300.0f;
                textInputHeight = 30.0f;
            }
            ImGui::SameLine();
            ImGui::Text("Speaker: %s", node.speaker.c_str());

            // Dialogue text - native text input button
            if (ImGui::Button("Edit Text")) {
                currentTextInputMode = TextInputMode::DIALOGUE;
                textInputBuffer = node.text;
                textInputActive = true;
                textInputCursorStartTime = millis();
                textInputX = 400.0f;
                textInputY = 200.0f;
                textInputWidth = 400.0f;
                textInputHeight = 100.0f;
            }
            ImGui::SameLine();
            ImGui::Text("Text: %s...", node.text.substr(0, 30).c_str());
            int imageIndex = 0;
            for (int i = 0; i < (int)availableImages.size(); ++i) {
                if (availableImages[i] == node.imagePath) {
                    imageIndex = i;
                    break;
                }
            }
            if (ImGui::Combo("Image Path", &imageIndex, [](void* data, int idx, const char** out_text) {
                const auto& vec = *static_cast<const std::vector<std::string>*>(data);
                if (idx >= 0 && idx < (int)vec.size()) {
                    *out_text = vec[idx].c_str();
                } else {
                    *out_text = "";
                }
                return true;
            }, (void*)&availableImages, (int)availableImages.size())) {
                node.imagePath = availableImages[imageIndex];
            }
            ImGui::InputInt("Transition Ms", &node.imageTransitionMs);
            int bgmIndex = 0;
            for (int i = 0; i < (int)availableBgms.size(); ++i) {
                if (availableBgms[i] == node.bgmPath) {
                    bgmIndex = i;
                    break;
                }
            }
            if (ImGui::Combo("BGM Path", &bgmIndex, [](void* data, int idx, const char** out_text) {
                const auto& vec = *static_cast<const std::vector<std::string>*>(data);
                if (idx >= 0 && idx < (int)vec.size()) {
                    *out_text = vec[idx].c_str();
                } else {
                    *out_text = "";
                }
                return true;
            }, (void*)&availableBgms, (int)availableBgms.size())) {
                node.bgmPath = availableBgms[bgmIndex];
            }
             // Choices
             ImGui::Text("Choices:");
             for (size_t i = 0; i < node.choices.size(); ++i) {
                 ImGui::PushID((int)i);
                  // Edit choice label button
                  if (ImGui::Button("Edit##choice")) {
                      currentTextInputMode = TextInputMode::CHOICE_LABEL;
                      textInputBuffer = node.choices[i].label;
                      textInputChoiceIndex = (int)i;
                      textInputActive = true;
                      textInputCursorStartTime = millis();
                      textInputX = 400.0f;
                      textInputY = 250.0f + i * 40.0f;
                      textInputWidth = 300.0f;
                      textInputHeight = 30.0f;
                  }
                 ImGui::SameLine();
                 ImGui::Text("Label: %s", node.choices[i].label.c_str());

                 ImGui::InputInt("Target Branch##target", &node.choices[i].targetBranchIndex);
                 ImGui::SameLine();
                 if (ImGui::Button("Remove##choice")) {
                     node.choices.erase(node.choices.begin() + i);
                     --i;
                 }
                 ImGui::PopID();
             }
             if (ImGui::Button("Add Choice")) {
                 node.choices.push_back({"", 0});
             }
            }
        }
        if (ImGui::Button("Save")) {
            saveDialogueNodes("../dialogue.json", nodes);
            rebuildGlobalNodes();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add New Story")) {
            // Create a new story with a default first node
            Story newStory;
            newStory.storyName = "New Story";

            DialogueNode firstNode;
            firstNode.branchIndex = 0;
            firstNode.speaker = "New Speaker";
            firstNode.text = "New story begins here...";
            firstNode.imagePath = "";
            firstNode.imageTransitionMs = 600;
            firstNode.bgmPath = "";

            newStory.nodes.push_back(firstNode);
            stories.push_back(newStory);

            // Switch to the newly created story
            currentStoryIndex = (int)stories.size() - 1;
            editingNode = 0;
            currentNode = 0;
            rebuildGlobalNodes();

            // Update branch and display
            if (!stories[currentStoryIndex].nodes.empty()) {
                currentBranch = stories[currentStoryIndex].nodes[0].branchIndex;
                rebuildCurrentBranchNodes(currentBranch);
                currentBranchPos = 0;
                startTyping();
            }

            // Save the changes immediately
            saveDialogueNodes("../dialogue.json", nodes);
        }
        ImGui::End();
    }

     // ImGui frame end
     imgui->end_frame();

     // Draw native text input box if active
     if (textInputActive && isEditingMode) {
         // Semi-transparent background for text input area
         fill(20, 30, 40, 200);
         stroke(136, 192, 112);
         strokeWeight(2.0f);
         rectMode(CORNER);
         rect(textInputX, textInputY, textInputWidth, textInputHeight);

         // Draw input label and text
         fill(224, 248, 208);
         pushMatrix();
         translate(textInputX + 10.0f, textInputY - 25.0f);
         scale(1.5f);
         switch (currentTextInputMode) {
             case TextInputMode::SPEAKER:
                 debug_text("Speaker:", 0, 0);
                 break;
             case TextInputMode::DIALOGUE:
                 debug_text("Dialogue Text:", 0, 0);
                 break;
             case TextInputMode::CHOICE_LABEL:
                 debug_text("Choice Label:", 0, 0);
                 break;
             default:
                 break;
         }
         popMatrix();

         // Draw text content (wrapped for multiline inputs)
         pushMatrix();
         translate(textInputX + 10.0f, textInputY + 5.0f);
         scale(1.2f);
         fill(224, 248, 208);

         // Calculate cursor position and draw text with cursor
         float char_w = (float)umfeld::UFont::char_width();
         float char_h = (float)umfeld::UFont::char_height();

         if (currentTextInputMode == TextInputMode::DIALOGUE) {
             // Wrap text for multiline display
             std::vector<std::string> lines = wrapTextByChars(textInputBuffer, 40);
             int lineCount = 0;
             int cursorLine = 0;
             int cursorCol = 0;
             int charCount = 0;

             // Find which line and column the cursor should be on
             for (size_t i = 0; i < lines.size() && i < 4; ++i) {
                 debug_text(lines[i], 0, (int)i * 12);
                 if (charCount + (int)lines[i].size() < (int)textInputBuffer.size()) {
                     charCount += lines[i].size() + 1; // +1 for space between words
                 } else {
                     cursorLine = (int)i;
                     cursorCol = (int)textInputBuffer.size() - charCount;
                     break;
                 }
                 lineCount++;
             }

              // Draw blinking cursor
              int timeElapsed = millis() - textInputCursorStartTime;
              if ((timeElapsed / 500) % 2 == 0) { // Blink every 500ms
                  stroke(136, 192, 112);
                  strokeWeight(2.0f);
                  float cursorX = cursorCol * char_w * 0.95f + 12.0f; // Slightly adjust for character width + offset right
                  float cursorY = cursorLine * 12 + 1;
                  line(cursorX, cursorY, cursorX, cursorY + char_h - 2);
              }
         } else {
             debug_text(textInputBuffer, 0, 0);

              // Draw blinking cursor for single-line input
              int timeElapsed = millis() - textInputCursorStartTime;
              if ((timeElapsed / 500) % 2 == 0) { // Blink every 500ms
                  stroke(136, 192, 112);
                  strokeWeight(2.0f);
                  float cursorX = textInputBuffer.size() * char_w * 0.95f + 12.0f;
                  float cursorY = 1;
                  line(cursorX, cursorY, cursorX, cursorY + char_h - 2);
              }
         }
         popMatrix();

         // Draw instructions
         fill(180, 200, 180);
         pushMatrix();
         translate(textInputX + 10.0f, textInputY + textInputHeight + 10.0f);
         scale(1.0f);
         debug_text("Type text, ENTER to confirm, ESC to cancel", 0, 0);
         popMatrix();
     }

     // Compute a linear triangle wave 0..1..0 for u_amount
    float t = millis() / 1000.0f;
    float freq = 0.125f; // use global adjustable frequency
    float phase = fmod(t * freq, 1.0f);
    float amount = (phase < 0.5f) ? (phase * 2.0f) : ((1.0f - phase) * 2.0f); // 0..1..0 linearly

    if (enable_shader) {
        shader(source_bayer_dither_shader);
        source_bayer_dither_shader->set_uniform("u_amount", amount);
    }

    rectMode(CENTER);
    translate(width / 2.0f, height / 2.0f);
    //rotateX(mouseY * -0.01f);
    //rotateY(mouseX * -0.01f);

    // Declare image draw dimensions outside the if block so they're accessible for dialogue layout
    float drawW_curr = 0.0f;
    float drawH_curr = 0.0f;

    // Draw current image (and crossfade to nextImage if transitioning)
    if (currentImage) {
        float scaleCurr = computeImageScale(currentImage);
        drawW_curr = currentImage->width * scaleCurr;
        drawH_curr = currentImage->height * scaleCurr;

        if (isImageTransitioning && nextImage) {
            int now = millis();
            float progress = (float)(now - imageTransitionStartMs) / (float)imageTransitionDurationMs;
            if (progress >= 1.0f) progress = 1.0f;
            int aCurr = (int)std::round((1.0f - progress) * 255.0f);
            int aNext = (int)std::round(progress * 255.0f);

            tint(255, aCurr);
            image(currentImage, 0, 0, drawW_curr, drawH_curr);
            tint(255, aNext);
            float scaleNext = computeImageScale(nextImage);
            float drawW_next = nextImage->width * scaleNext;
            float drawH_next = nextImage->height * scaleNext;
            image(nextImage, 0, 0, drawW_next, drawH_next);
            tint(255, 255); // reset

            if (progress >= 1.0f) {
                // finish transition
                currentImage = nextImage;
                currentImagePath = nextImagePath;
                nextImage = nullptr;
                nextImagePath.clear();
                isImageTransitioning = false;
            }
        } else {
            tint(255, 255);
            image(currentImage, 0, 0, drawW_curr, drawH_curr);
        }
    }

    if (enable_shader) shader();

    // --- Draw dialog overlay ---
    // ensure no shader is active so text rendering works normally
    shader();
    // dialog box in screen coordinates (not affected by previous translate())
    pushMatrix();
    // undo the earlier translate(width/2, height/2) by translating back to top-left
    translate(-width / 2.0f, -height / 2.0f);

    // Dialog layout
    // Set dialogue width close to image width, but constrain to reasonable bounds
    float dlg_w_min = width * 0.65f;  // minimum 65% of window width (wider for small images)
    float dlg_w_max = width * 0.9f;  // maximum 90% of window width
    float dlg_w = std::clamp(drawW_curr, dlg_w_min, dlg_w_max);

    // We'll compute dlg_h dynamically to tightly fit the text (but cap it to the previous max to avoid huge boxes)
    const float dlg_h_max = height * 0.4f; // adjusted to fit below image area
    float dlg_x = (width - dlg_w) / 2.0f; // Center dialogue box horizontally
    float dlg_y = height * 0.55f; // adjusted to start below image area
    float padding = 8.0f; // horizontal padding (reduced to tighten box)

    // Semi-transparent background will be drawn after we compute the final dlg_h

    // Small safety inset so glyphs don't touch the border
    const float safety_inset = 6.0f; // reduced inset
    float text_x = dlg_x + padding + safety_inset;
    float text_y = dlg_y + padding + safety_inset;

    // Scales (explicit)
    const float speaker_scale = 2.2f; // speaker larger
    const float para_scale = 1.6f;   // enlarged paragraph scale to improve readability

    // Compute wrapping using actual debug font cell size scaled by para_scale
    float scaled_char_w = (float)umfeld::UFont::char_width() * para_scale;
    float scaled_char_h = (float)umfeld::UFont::char_height() * para_scale;

    // reduce max_chars by 2 to avoid boundary overlap due to rounding/antialiasing
    float text_w = dlg_w - (padding + safety_inset) * 2.0f;
    int max_chars = std::max(8, (int)std::floor(text_w / std::max(1.0f, scaled_char_w)) - 2);

    // Update typewriter state (unchanged)
    int now = millis();
    const std::string& fullText = nodes[currentNode].text;
    if (isTyping && textIndex < (int)fullText.size()) {
        if (now - lastTextTime >= textIntervalMs) {
            lastTextTime = now;
            visibleText += fullText[textIndex++];
        }
    }
    if (isTyping && textIndex >= (int)fullText.size()) {
        stopTyping();
    }

    // First, wrap the current visible text into lines using the computed max_chars
    std::vector<std::string> lines = wrapTextByChars(visibleText, max_chars);

    // compute leading from debug font height and scale
    float leading_unscaled = (float)umfeld::UFont::char_height(); // unscaled line height
    // slightly reduce leading to fit more lines if needed but keep readability
    float leading_val = (leading_unscaled * para_scale) * 0.92f;

    // compute header area (speaker rendered height)
    float speaker_height_px = (float)umfeld::UFont::char_height() * speaker_scale;
    float header_area = speaker_height_px;

    // bottom margin to keep some space under the paragraph
    float bottom_margin = scaled_char_h * 0.9f; // reduced bottom margin to tighten box

    // compute the height needed to fit all current lines
    float needed_h = (padding + safety_inset) * 2.0f + header_area + bottom_margin + (float)lines.size() * leading_val;

    // If this node has choices, reserve space for them so the dialog doesn't jump when choices appear
    size_t numChoices = nodes[currentNode].choices.size();
    float choices_area = 0.0f;
    const float choice_button_h = 28.0f * para_scale; // scaled button height
    const float choice_spacing = 8.0f;
    if (numChoices > 0) {
        // Reserve space for up to all choices, but we'll constrain them to fit
        choices_area = (choice_button_h + choice_spacing) * (float)numChoices + choice_spacing;
        needed_h += choices_area;
    }

    // clamp the dialog height to a sensible range
    const float dlg_h_min = 80.0f; // don't let it shrink too small
    float dlg_h = std::min(dlg_h_max, std::max(dlg_h_min, needed_h));

    // Store the dialogue box rectangle for click detection
    dialogueBoxRect = {dlg_x, dlg_y, dlg_w, dlg_h};

    // If we had to cap the height, recompute how many lines fit and truncate with ellipsis
    bool truncated = false;
    if (needed_h > dlg_h) {
        truncated = true;
        // recompute available vertical space for lines (excluding choices area)
        float available_h = dlg_h - (padding + safety_inset) * 2.0f - header_area - bottom_margin - choices_area;
        int max_lines = std::max(1, (int)std::floor(available_h / leading_val));
        if ((int)lines.size() > max_lines) {
            lines.resize(max_lines);
        }
    }

    // If truncated, ensure ellipsis fits: trim last line to make room for "..."
    if (truncated && !lines.empty()) {
        std::string& last = lines.back();
        if ((int)last.size() > max_chars - 3) {
            last = last.substr(0, std::max(0, max_chars - 3)) + "...";
        } else {
            last += "...";
        }
    }

    // Semi-transparent background
    fill(8, 24, 32, 180); // black with alpha
    noStroke();
    rect(dlg_x + dlg_w / 2.0f, dlg_y + dlg_h / 2.0f, dlg_w, dlg_h);

    // Green border
    stroke(136, 192, 112);
    strokeWeight(3.0f);
    noFill();
    rect(dlg_x + dlg_w / 2.0f, dlg_y + dlg_h / 2.0f, dlg_w, dlg_h);

    // compute paragraph origin below header based on speaker scale and debug font height
    float para_y = text_y + speaker_height_px + 6.0f; // smaller gap after speaker

    // Draw speaker (larger) and paragraph with scaling: set fill and use scaled debug_text
    // Speaker
    pushMatrix();
    translate(text_x, text_y);
    scale(speaker_scale);
    fill(136, 192, 112); // speaker name in green
    debug_text(nodes[currentNode].speaker, 0, 0);
    popMatrix();

    // Paragraph
    pushMatrix();
    translate(text_x, para_y);
    scale(para_scale);
    fill(224, 248, 208); // ensure paragraph text is white
    // Use global tracking factor (adjustable)
    float char_w_unscaled = (float)umfeld::UFont::char_width();

    // compute max characters that fit within the text box width (in unscaled coordinates)
    float text_w_unscaled = text_w / para_scale;
    int max_chars_line = std::max(1, (int)std::floor(text_w_unscaled / std::max(1.0f, char_w_unscaled * para_tracking)));

    // compute unscaled leading to use while rendering (we are about to call scale(para_scale))
    float unscaled_leading = leading_val / para_scale; // so that scale(para_scale) * unscaled_leading == leading_val

    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        for (size_t j = 0; j < line.size(); ++j) {
            // Constrain character position to stay within text box bounds
            if ((int)j > max_chars_line) break; // skip characters that overflow horizontally

            std::string ch(1, line[j]);
            int xi = (int)std::round(j * char_w_unscaled * para_tracking);
            int yi = (int)std::round(i * unscaled_leading);
            debug_text(ch, xi, yi);
        }
    }
    popMatrix();

    // Draw choice buttons if available and typing is finished
    currentChoiceRects.clear();
    if (numChoices > 0 && !isTyping) {
        // compute button geometry in screen coordinates
        float btn_w = std::min(dlg_w * 0.6f, 300.0f);
        float btn_h = choice_button_h;

        // Constrain buttons to fit inside dialog box with padding
        float available_y = dlg_y + dlg_h - padding - safety_inset;
        float max_total_h = available_y - (dlg_y + padding + safety_inset);

        // If buttons don't fit, reduce their size or skip some
        size_t visibleChoices = numChoices;
        if ((float)numChoices * (btn_h + choice_spacing) > max_total_h) {
            visibleChoices = std::max(size_t(1), (size_t)std::floor(max_total_h / (btn_h + choice_spacing)));
        }

        float total_h = (btn_h + choice_spacing) * (float)visibleChoices;
        // start Y so buttons are above the bottom padding inside the dialog
        float start_y = dlg_y + dlg_h - padding - safety_inset - total_h;

        // Ensure start_y doesn't go above text area (with safety margin)
        float min_y = dlg_y + padding + safety_inset + speaker_height_px + 12.0f + (float)lines.size() * leading_val + 6.0f;
        start_y = std::max(start_y, min_y);

        for (size_t i = 0; i < visibleChoices; ++i) {
            float bx = dlg_x + (dlg_w - btn_w) / 2.0f;
            float by = start_y + i * (btn_h + choice_spacing);

            // Ensure button stays within dialog bounds
            by = std::min(by, dlg_y + dlg_h - padding - safety_inset - btn_h);

            // draw button (top-left coordinates)
            stroke(136, 192, 112);
            strokeWeight(3.0f);
            fill(8, 24, 32, 220);
            noStroke();
            rectMode(CORNER);
            rect(bx, by, btn_w, btn_h);

            // label (no numeric hotkey, no ellipsis)
            std::string label = nodes[currentNode].choices[i].label;

            // Truncate label if it would overflow the button
            float button_text_space = btn_w - 16.0f; // 8px padding on each side
            float scaled_char_w_btn = (float)umfeld::UFont::char_width() * para_scale;
            int max_label_chars = std::max(3, (int)std::floor(button_text_space / std::max(1.0f, scaled_char_w_btn)));
            if ((int)label.size() > max_label_chars) {
                label = label.substr(0, std::max(3, max_label_chars));
            }

            pushMatrix();
            float scaled_char_h = (float)umfeld::UFont::char_height() * para_scale;
            float text_width = (float)label.size() * scaled_char_w_btn;
            float text_x = bx + (btn_w - text_width) / 2.0f;
            float text_y = by + (btn_h - scaled_char_h) / 2.0f;
            translate(text_x, text_y);
            scale(para_scale);
            fill(224, 248, 208);
            debug_text(label, 0, 0);
            popMatrix();

            // store rect for click detection (top-left x,y)
            RectF r{ bx, by, btn_w, btn_h };
            currentChoiceRects.push_back(r);
        }
    }
      // restore rect mode
      rectMode(CENTER);
     rectMode(CENTER);
      popMatrix();
     rectMode(CENTER);
      // --- Draw help text at top right ---
      pushMatrix();
      translate(-width / 2.0f, -height / 2.0f);
      fill(136, 192, 112, 180); // green with transparency
      float helpTextX = width - 340.0f;
      float helpTextY = 20.0f;
      rectMode(CORNER);
      pushMatrix();
      translate(helpTextX, helpTextY);
      scale(1.2f);
      debug_text("press tab to switch", 0, 0);
      debug_text("between editing and playing", 0, 12);
      popMatrix();
      popMatrix();

      // --- Draw intro screen (only in playing mode) ---
      if (!isEditingMode && showIntroScreen) {

     // --- Draw intro screen (only in playing mode) ---
     // --- Draw intro screen (only in playing mode) ---
     if (!isEditingMode && showIntroScreen) {
         // Save the current matrix state
         pushMatrix();

         // Undo the transformations to get back to screen coordinates
         translate(-width / 2.0f, -height / 2.0f);

         // Semi-transparent overlay covering entire screen
         fill(8, 24, 32, 245);
         rectMode(CORNER);
         rect(0, 0, width, height);

         // Center the intro content
         float centerX = width / 2.0f;
         float centerY = height / 2.0f;

         // Left arrow button
         float leftArrowX = centerX - arrowButtonSpacing;
         float leftArrowY = centerY - 150.0f;
         leftArrowRect = {leftArrowX - arrowButtonSize / 2.0f, leftArrowY - arrowButtonSize / 2.0f, arrowButtonSize, arrowButtonSize};

         fill(136, 192, 112, stories.size() > 1 ? 200 : 100);
         stroke(136, 192, 112);
         strokeWeight(2.0f);
         rectMode(CENTER);
         rect(leftArrowX, leftArrowY, arrowButtonSize, arrowButtonSize);

         fill(8, 24, 32);
         pushMatrix();
         translate(leftArrowX, leftArrowY);
         scale(2.0f);
         debug_text("<-", -(int)umfeld::UFont::char_width(), -(int)umfeld::UFont::char_height() / 2);
         popMatrix();

         // Right arrow button
         float rightArrowX = centerX + arrowButtonSpacing;
         float rightArrowY = centerY - 150.0f;
         rightArrowRect = {rightArrowX - arrowButtonSize / 2.0f, rightArrowY - arrowButtonSize / 2.0f, arrowButtonSize, arrowButtonSize};

         fill(136, 192, 112, stories.size() > 1 ? 200 : 100);
         stroke(136, 192, 112);
         strokeWeight(2.0f);
         rectMode(CENTER);
         rect(rightArrowX, rightArrowY, arrowButtonSize, arrowButtonSize);

         fill(8, 24, 32);
         pushMatrix();
         translate(rightArrowX, rightArrowY);
         scale(2.0f);
         debug_text("->", -(int)umfeld::UFont::char_width(), -(int)umfeld::UFont::char_height() / 2);
         popMatrix();

         // Title/Story Name - positioned in upper-middle area
         std::string storyTitle = !stories.empty() ? stories[currentStoryIndex].storyName : "Story";
         pushMatrix();
         translate(centerX, centerY - 80.0f);
         scale(3.5f);
         fill(136, 192, 112);
         int titleWidth = (int)storyTitle.size() * (int)umfeld::UFont::char_width();
         debug_text(storyTitle, -titleWidth / 2, 0);
         popMatrix();

         // Start button - better positioned
         float buttonX = centerX - introButtonWidth / 2.0f;
         float buttonY = centerY + 100.0f;

         // Button background
         fill(136, 192, 112, 200);
         noStroke();
         rectMode(CORNER);
         rect(buttonX, buttonY, introButtonWidth, introButtonHeight);

         // Button border
         stroke(136, 192, 112);
         strokeWeight(2.0f);
         noFill();
         rect(buttonX, buttonY, introButtonWidth, introButtonHeight);

         // Button text
         pushMatrix();
         translate(centerX, buttonY + introButtonHeight / 2.0f);
         fill(8, 24, 32);
         scale(2.0f);
         std::string btnText = "START";
         int btnWidth = (int)btnText.size() * (int)umfeld::UFont::char_width();
         debug_text(btnText, -btnWidth / 2, -(int)umfeld::UFont::char_height() / 2);
         popMatrix();

         // Store button rectangle for click detection
         dialogueBoxRect = {buttonX, buttonY, introButtonWidth, introButtonHeight};

         // Restore the previous matrix state
         popMatrix();
         return; // Skip drawing the rest when intro screen is active
     }
}

void audioEvent(const PAudio& audio) {
    float blip_buffer[audio.buffer_size];
    float bgm_buffer[audio.buffer_size];

    for (int i = 0; i < audio.buffer_size; i++) {
        // Process blip sound effect
        float blip_sample = blip_sampler ? blip_sampler->process() : 0.0f;
        blip_buffer[i] = blip_sample;

        // Process background music
        float bgm_sample = bgm_playing && bgm_sampler ? bgm_sampler->process() : 0.0f;
        bgm_buffer[i] = bgm_sample;
    }

    // Mix blip and background music
    float mixed_buffer[audio.buffer_size];
    for (int i = 0; i < audio.buffer_size; i++) {
        mixed_buffer[i] = blip_buffer[i] + bgm_buffer[i];
    }

    if (audio.output_channels == 2) {
        merge_interleaved_stereo(mixed_buffer, mixed_buffer, audio.output_buffer, audio.buffer_size);
    }
}

void shutdown() {
    if (blip_sampler) {
        delete blip_sampler;
        blip_sampler = nullptr;
    }
    if (bgm_sampler) {
        delete bgm_sampler;
        bgm_sampler = nullptr;
    }
}

// Rebuild the cached list of node indices that belong to branchId (preserve original order)
void rebuildCurrentBranchNodes(int branchId) {
    currentBranchNodes.clear();
    currentBranchPos = -1;
    for (int i = 0; i < (int)nodes.size(); ++i) {
        if (nodes[i].branchIndex == branchId) currentBranchNodes.push_back(i);
    }
}

// Helper: find the first node index that belongs to the requested branch ID
int findNodeIndexForBranch(int branchId) {
    for (int i = 0; i < (int)nodes.size(); ++i) {
        if (nodes[i].branchIndex == branchId) return i;
    }
    return -1;
}

// Helper: find the next node index inside the given branch, using the cached list
// Returns -1 if there is no next node in the branch (caller should fallback)
int findNextNodeInBranchCached() {
    if (currentBranch < 0 || currentBranchNodes.empty() || currentBranchPos < 0) return -1;
    if (currentBranchPos + 1 < (int)currentBranchNodes.size()) {
        return currentBranchNodes[currentBranchPos + 1];
    }
    return -1; // no next node in branch
}

// fast-forward / advance on mouse click
void mousePressed() {
     // Disable all interaction when in editing mode
     if (isEditingMode) return;

     // Handle intro screen interactions
     if (showIntroScreen) {
         // Left arrow - previous story
         if (leftArrowRect.contains((float)mouseX, (float)mouseY) && stories.size() > 1) {
             currentStoryIndex = (currentStoryIndex - 1 + stories.size()) % stories.size();
             currentNode = 0;
             rebuildNodesForCurrentStory(); // Rebuild nodes for the new story
             currentBranch = stories[currentStoryIndex].nodes.empty() ? -1 : stories[currentStoryIndex].nodes[0].branchIndex;
             rebuildCurrentBranchNodes(currentBranch);
             currentBranchPos = 0;
             // Load first node's image and BGM
             if (!stories[currentStoryIndex].nodes.empty()) {
                 if (!stories[currentStoryIndex].nodes[0].imagePath.empty()) {
                     setTargetImage(stories[currentStoryIndex].nodes[0].imagePath, stories[currentStoryIndex].nodes[0].imageTransitionMs);
                 }
                 if (!stories[currentStoryIndex].nodes[0].bgmPath.empty()) {
                     if (bgm_sampler) {
                         bgm_sampler->stop();
                         delete bgm_sampler;
                         bgm_sampler = nullptr;
                     }
                     bgm_sampler = loadSample(stories[currentStoryIndex].nodes[0].bgmPath);
                     if (bgm_sampler) {
                         bgm_sampler->set_amplitude(0.05f);
                         bgm_sampler->set_looping();
                         bgm_sampler->play();
                         bgm_playing = true;
                     }
                 }
             }
             return;
         }

         // Right arrow - next story
         if (rightArrowRect.contains((float)mouseX, (float)mouseY) && stories.size() > 1) {
             currentStoryIndex = (currentStoryIndex + 1) % stories.size();
             currentNode = 0;
             rebuildNodesForCurrentStory(); // Rebuild nodes for the new story
             currentBranch = stories[currentStoryIndex].nodes.empty() ? -1 : stories[currentStoryIndex].nodes[0].branchIndex;
             rebuildCurrentBranchNodes(currentBranch);
             currentBranchPos = 0;
             // Load first node's image and BGM
             if (!stories[currentStoryIndex].nodes.empty()) {
                 if (!stories[currentStoryIndex].nodes[0].imagePath.empty()) {
                     setTargetImage(stories[currentStoryIndex].nodes[0].imagePath, stories[currentStoryIndex].nodes[0].imageTransitionMs);
                 }
                 if (!stories[currentStoryIndex].nodes[0].bgmPath.empty()) {
                     if (bgm_sampler) {
                         bgm_sampler->stop();
                         delete bgm_sampler;
                         bgm_sampler = nullptr;
                     }
                     bgm_sampler = loadSample(stories[currentStoryIndex].nodes[0].bgmPath);
                     if (bgm_sampler) {
                         bgm_sampler->set_amplitude(0.05f);
                         bgm_sampler->set_looping();
                         bgm_sampler->play();
                         bgm_playing = true;
                     }
                 }
             }
             return;
         }

         // Start button
         if (dialogueBoxRect.contains((float)mouseX, (float)mouseY)) {
             showIntroScreen = false;
             startTyping();
         }
         return;
     }

     if (!dialogueBoxRect.contains((float)mouseX, (float)mouseY)) return;

    const std::string& fullText = nodes[currentNode].text;

    // Fast-forward text if typing
    if (isTyping && textIndex < (int)fullText.size()) {
        visibleText = fullText;
        textIndex = fullText.size();
        stopTyping();
        return;
    }

    // If choices are available and text finished, check for clicks on them
    if (!isTyping && !currentChoiceRects.empty()) {
        // mouseX/mouseY are screen coords relative to window
        for (size_t i = 0; i < currentChoiceRects.size(); ++i) {
            if (currentChoiceRects[i].contains((float)mouseX, (float)mouseY)) {
                int targetBranch = nodes[currentNode].choices[i].targetBranchIndex;
                // Resolve branch ID to an actual node index
                int resolvedIndex = findNodeIndexForBranch(targetBranch);
                if (resolvedIndex >= 0 && resolvedIndex < (int)nodes.size()) {
                    currentNode = resolvedIndex;
                    currentBranch = nodes[resolvedIndex].branchIndex; // switch active branch
                    rebuildCurrentBranchNodes(currentBranch);
                    // set currentBranchPos to the index of resolvedIndex inside the new list
                    for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
                        if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
                    }
                    currentChoiceRects.clear();
                    // start image transition if requested by the node
                    if (!nodes[currentNode].imagePath.empty()) {
                        setTargetImage(nodes[currentNode].imagePath, nodes[currentNode].imageTransitionMs);
                    }
                    // Change BGM if specified by the node
                    if (!nodes[currentNode].bgmPath.empty()) {
                        if (bgm_sampler) {
                            bgm_sampler->stop();
                            delete bgm_sampler;
                            bgm_sampler = nullptr;
                        }
                        bgm_sampler = loadSample(nodes[currentNode].bgmPath);
                        if (bgm_sampler) {
                            bgm_sampler->set_amplitude(0.05f); // set BGM volume lower than blip
                            bgm_sampler->set_looping(); // enable looping
                            bgm_sampler->play();
                            bgm_playing = true;
                        }
                    }
                    startTyping();
                    return;
                }
                // If resolution failed, ignore the click (could log or fallback)
            }
        }
    }

    // Advance node (fallback behaviour) but stay inside the current branch if set
    if (currentBranch >= 0) {
        int nextIndex = findNextNodeInBranchCached();
        if (nextIndex >= 0) {
            currentNode = nextIndex;
            ++currentBranchPos;
        } else {
            // no next node in branch: do not leave the branch; stop advancing further
            // Alternatively, fallback to global advance (commented out).
            // currentNode++;
            // if (currentNode >= (int)nodes.size()) currentNode = 0;
        }
    } else {
        currentNode++;
        if (currentNode >= (int)nodes.size()) currentNode = 0;
    }

    // Start typing next node
    // set currentBranchPos to the index of currentNode inside the current branch
    currentBranchPos = -1;
    for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
        if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
    }
    // start image transition if requested by the node
    if (!nodes[currentNode].imagePath.empty()) {
        setTargetImage(nodes[currentNode].imagePath, nodes[currentNode].imageTransitionMs);
    }
    // Change BGM if specified by the node
    if (!nodes[currentNode].bgmPath.empty()) {
        if (bgm_sampler) {
            bgm_sampler->stop();
            delete bgm_sampler;
            bgm_sampler = nullptr;
        }
        bgm_sampler = loadSample(nodes[currentNode].bgmPath);
        if (bgm_sampler) {
            bgm_sampler->set_amplitude(0.05f); // set BGM volume lower than blip
            bgm_sampler->set_looping(); // enable looping
            bgm_sampler->play();
            bgm_playing = true;
        }
    }
    startTyping();
}

// Keyboard control to tweak tracking at runtime
void keyPressed() {
    // Handle native text input if active
    if (textInputActive && isEditingMode) {
        if (key == 13) { // ENTER key - confirm input
            // Get reference to the current node
            DialogueNode* nodePtr = nullptr;
            if (!stories.empty() && currentStoryIndex >= 0 && currentStoryIndex < (int)stories.size()) {
                if (editingNode < (int)stories[currentStoryIndex].nodes.size()) {
                    nodePtr = &stories[currentStoryIndex].nodes[editingNode];
                }
            }
            if (!nodePtr && editingNode < (int)nodes.size()) {
                nodePtr = &nodes[editingNode];
            }

            if (nodePtr) {
                switch (currentTextInputMode) {
                    case TextInputMode::SPEAKER:
                        nodePtr->speaker = textInputBuffer;
                        break;
                    case TextInputMode::DIALOGUE:
                        nodePtr->text = textInputBuffer;
                        break;
                    case TextInputMode::CHOICE_LABEL:
                        if (textInputChoiceIndex >= 0 && textInputChoiceIndex < (int)nodePtr->choices.size()) {
                            nodePtr->choices[textInputChoiceIndex].label = textInputBuffer;
                        }
                        break;
                    default:
                        break;
                }
            }

            textInputActive = false;
            currentTextInputMode = TextInputMode::NONE;
            textInputBuffer.clear();
            textInputChoiceIndex = -1;
            return;
        } else if (key == 27) { // ESC key - cancel input
            textInputActive = false;
            currentTextInputMode = TextInputMode::NONE;
            textInputBuffer.clear();
            textInputChoiceIndex = -1;
            return;
        } else if (key == 8) { // Backspace
            if (!textInputBuffer.empty()) {
                textInputBuffer.pop_back();
            }
            return;
        } else if (key >= 32 && key <= 126) { // Printable ASCII characters
            textInputBuffer += (char)key;
            return;
        }
        return; // Don't process other keys while text input is active
    }

      // Tab to toggle between editing and playing mode
       if (key == 9) { // Tab key
          isEditingMode = !isEditingMode;
          // Reset to first dialogue node when switching modes
          currentNode = 0;
          currentBranch = nodes.empty() ? -1 : nodes[0].branchIndex;
          rebuildCurrentBranchNodes(currentBranch);
          currentBranchPos = 0;
          currentChoiceRects.clear();
          // Reapply styling when entering editing mode
          if (isEditingMode) {
              imguiStyleInitialized = false;
          } else {
              // Show intro screen when entering playing mode
              showIntroScreen = true;
              stopTyping();
          }
          // Start typing the first node
          if (isEditingMode) {
              startTyping();
          }
        // Load image and BGM from the first node
        if (!nodes.empty()) {
            if (!nodes[0].imagePath.empty()) {
                setTargetImage(nodes[0].imagePath, nodes[0].imageTransitionMs);
            }
            if (!nodes[0].bgmPath.empty()) {
                if (bgm_sampler) {
                    bgm_sampler->stop();
                    delete bgm_sampler;
                    bgm_sampler = nullptr;
                }
                bgm_sampler = loadSample(nodes[0].bgmPath);
                if (bgm_sampler) {
                    bgm_sampler->set_amplitude(0.05f);
                    bgm_sampler->set_looping();
                    bgm_sampler->play();
                    bgm_playing = true;
                }
            }
        }
        return;
    }

    // If choices are visible and typing finished, allow numeric selection (1..9)
    if (!isTyping && !currentChoiceRects.empty()) {
        if (key >= '1' && key <= '9') {
            int idx = key - '1';
            if (idx >= 0 && idx < (int)nodes[currentNode].choices.size()) {
                int targetBranch = nodes[currentNode].choices[idx].targetBranchIndex;
                int resolvedIndex = findNodeIndexForBranch(targetBranch);
                if (resolvedIndex >= 0 && resolvedIndex < (int)nodes.size()) {
                    currentNode = resolvedIndex;
                    currentBranch = nodes[resolvedIndex].branchIndex; // switch active branch
                    rebuildCurrentBranchNodes(currentBranch);
                    for (size_t k = 0; k < currentBranchNodes.size(); ++k) {
                        if (currentBranchNodes[k] == currentNode) { currentBranchPos = (int)k; break; }
                    }
                    currentChoiceRects.clear();
                    // start image transition if requested by the node
                    if (!nodes[currentNode].imagePath.empty()) {
                        setTargetImage(nodes[currentNode].imagePath, nodes[currentNode].imageTransitionMs);
                    }
                    // Change BGM if specified by the node
                    if (!nodes[currentNode].bgmPath.empty()) {
                        if (bgm_sampler) {
                            bgm_sampler->stop();
                            delete bgm_sampler;
                            bgm_sampler = nullptr;
                        }
                        bgm_sampler = loadSample(nodes[currentNode].bgmPath);
                        if (bgm_sampler) {
                            bgm_sampler->set_amplitude(0.05f); // set BGM volume lower than blip
                            bgm_sampler->set_looping(); // enable looping
                            bgm_sampler->play();
                            bgm_playing = true;
                        }
                    }
                    startTyping();
                    return;
                }
            }
        }
    }

    // '[' decreases tracking, ']' increases tracking
    if (key == '[') {
        para_tracking = std::max(0.3f, para_tracking - 0.02f);
    } else if (key == ']') {
        para_tracking = std::min(1.2f, para_tracking + 0.02f);
    } else if (key == 's') {
        saveDialogueNodes("../dialogue.json", nodes);
    }
}

// Helper function to compute scale for image to fit within top area
float computeImageScale(PImage* img) {
    if (!img) return 1.0f;
    float maxW = width * 0.8f;
    float maxH = height * 0.5f;
    float scaleX = maxW / (float)img->width;
    float scaleY = maxH / (float)img->height;
    return std::min(scaleX, scaleY);
}

