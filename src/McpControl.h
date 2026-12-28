#pragma once

// SCHLAG-specific MCP tool surface (local HTTP server on 127.0.0.1:61171).
// Owned by SchlagAudioProcessor so the server runs while the editor is closed.

#include "McpServer.h"

class SchlagAudioProcessor;

class SchlagMcp
{
public:
    static constexpr int kDefaultPort = 61171;

    explicit SchlagMcp(SchlagAudioProcessor& processorIn);
    ~SchlagMcp();

    bool setEnabled(bool enabled);
    bool isEnabled() const { return server.isRunning(); }
    int getPort() const { return server.isRunning() ? server.getPort() : kDefaultPort; }
    juce::String getUrl() const
    {
        if (server.isRunning())
            return server.getUrl();

        return "http://127.0.0.1:" + juce::String(kDefaultPort) + "/mcp";
    }
    juce::String getStatusText() const;

    // Direct synchronous tool call for tests/harness (no HTTP round trip).
    klangmcp::ToolResult handleToolForTests(const juce::String& name,
                                            const juce::var& arguments);

private:
    std::vector<klangmcp::Tool> buildTools() const;
    klangmcp::ToolResult callTool(const juce::String& name,
                                  const juce::var& arguments);
    klangmcp::ToolResult callToolOnMessageThread(const juce::String& name,
                                                 const juce::var& arguments);

    SchlagAudioProcessor& processor;
    klangmcp::HttpServer server;
    juce::String lastError;
};
