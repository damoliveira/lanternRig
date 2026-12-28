#pragma once

#include <JuceHeader.h>
#include "Network/WebRemoteServer.h"
#include "UI/PixelArtAssets.h"
#include "UI/QrCodeGenerator.h"

namespace worship
{

/**
 * Pixel-Art Phone Remote ("PokéNav / Communicator") Control & QR Code Popup Dialog.
 * Displays live Wi-Fi URL, ON/OFF toggle, Copy URL button, and an ISO-18004 pixel QR Code
 * rendered at exact integer nearest-neighbor scale for instant phone camera scanning.
 */
class PhoneRemoteDialog final : public juce::Component
{
public:
    explicit PhoneRemoteDialog(WebRemoteServer& srv)
        : server(srv)
    {
        titleLabel.setText("POKENAV // PHONE WIFI REMOTE", juce::dontSendNotification);
        titleLabel.setFont(juce::FontOptions(12.5f, juce::Font::bold));
        titleLabel.setColour(juce::Label::textColourId, PixelPalette::textGold);
        titleLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(titleLabel);

        urlLabel.setFont(juce::FontOptions(12.0f, juce::Font::bold));
        urlLabel.setColour(juce::Label::textColourId, PixelPalette::inputCyan);
        urlLabel.setColour(juce::Label::backgroundColourId, PixelPalette::panelWell);
        urlLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(urlLabel);

        toggleButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1F3354));
        toggleButton.setColour(juce::TextButton::textColourOffId, PixelPalette::textPrimary);
        toggleButton.setTooltip("Start or stop the local Wi-Fi web remote server on port 8080.");
        toggleButton.onClick = [this]
        {
            if (server.isRunning())
                server.stopServer();
            else
                server.startServer(8080);
            refreshState();
        };
        addAndMakeVisible(toggleButton);

        copyButton.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF155E75));
        copyButton.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        copyButton.setTooltip("Copy the Wi-Fi remote URL to the clipboard.");
        copyButton.onClick = [this]
        {
            if (server.isRunning())
            {
                juce::SystemClipboard::copyTextToClipboard(server.getRemoteUrl());
                copyButton.setButtonText("COPIED!");
            }
        };
        addAndMakeVisible(copyButton);

        noteLabel.setText("Point phone camera at QR on same Wi-Fi.\nAllow Windows Firewall (Private Network) if prompted.",
                          juce::dontSendNotification);
        noteLabel.setFont(juce::FontOptions(9.0f, juce::Font::plain));
        noteLabel.setColour(juce::Label::textColourId, PixelPalette::textMuted);
        noteLabel.setJustificationType(juce::Justification::centred);
        addAndMakeVisible(noteLabel);

        refreshState();
        setSize(380, 440);
    }

    static void show(WebRemoteServer& srv, juce::Component* parent)
    {
        juce::DialogWindow::LaunchOptions opts;
        opts.dialogTitle = "Rig Dos Lanterna - Power Ring Wi-Fi Remote";
        opts.dialogBackgroundColour = PixelPalette::bgCanvas;
        opts.content.setOwned(new PhoneRemoteDialog(srv));
        opts.componentToCentreAround = parent;
        opts.useNativeTitleBar = false;
        opts.resizable = false;
        opts.launchAsync();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(PixelPalette::bgCanvas);
        PixelArtAssets::drawPixelFrame(g, getLocalBounds().reduced(8),
                                       PixelPalette::panelBody, PixelPalette::outlineDark,
                                       PixelPalette::bevelLight, PixelPalette::bevelShadow, false);

        // Crisp pixel frame holding the integer-scaled QR Code
        PixelArtAssets::drawPixelFrame(g, qrFrameBounds,
                                       server.isRunning() ? juce::Colours::white : PixelPalette::panelWell,
                                       PixelPalette::outlineDark,
                                       PixelPalette::textGold, PixelPalette::bevelLight, false);

        if (server.isRunning() && qrImage.isValid())
        {
            const int innerSize = std::min(qrFrameBounds.getWidth(), qrFrameBounds.getHeight()) - 16;
            const int scale = std::max(1, innerSize / qrImage.getWidth());
            const int drawW = qrImage.getWidth() * scale;
            const int drawH = qrImage.getHeight() * scale;
            const int dx = qrFrameBounds.getCentreX() - drawW / 2;
            const int dy = qrFrameBounds.getCentreY() - drawH / 2;
            PixelArtAssets::drawPixelBlit(g, qrImage, dx, dy, scale);
        }
        else
        {
            g.setColour(PixelPalette::textMuted);
            g.setFont(juce::FontOptions(11.0f, juce::Font::bold));
            g.drawText("SERVER OFFLINE", qrFrameBounds, juce::Justification::centred, false);
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(18);
        titleLabel.setBounds(b.removeFromTop(24));
        b.removeFromTop(6);

        auto urlRow = b.removeFromTop(28);
        urlLabel.setBounds(urlRow);
        b.removeFromTop(8);

        auto btnRow = b.removeFromTop(28);
        toggleButton.setBounds(btnRow.removeFromLeft(btnRow.getWidth() / 2 - 4));
        btnRow.removeFromLeft(8);
        copyButton.setBounds(btnRow);
        b.removeFromTop(10);

        noteLabel.setBounds(b.removeFromBottom(36));
        b.removeFromBottom(6);

        const int qSide = std::min(b.getWidth(), b.getHeight());
        qrFrameBounds = b.withSizeKeepingCentre(qSide, qSide);
    }

private:
    void refreshState()
    {
        const bool on = server.isRunning();
        const auto url = server.getRemoteUrl();
        urlLabel.setText(url, juce::dontSendNotification);
        toggleButton.setButtonText(on ? "REMOTE: ON" : "REMOTE: OFF");
        toggleButton.setColour(juce::TextButton::buttonColourId,
                               on ? LanternUI::deepTint : juce::Colour(0xFF471E29));
        copyButton.setButtonText("COPY URL");
        copyButton.setEnabled(on);

        if (on)
            qrImage = QrCodeGenerator::renderToPixelImage(url.toStdString(), 2);
        else
            qrImage = {};
        repaint();
    }

    WebRemoteServer&     server;
    juce::Label          titleLabel;
    juce::Label          urlLabel;
    juce::TextButton     toggleButton { "REMOTE: ON" };
    juce::TextButton     copyButton   { "COPY URL" };
    juce::Label          noteLabel;
    juce::Rectangle<int> qrFrameBounds;
    juce::Image          qrImage;
};

} // namespace worship
