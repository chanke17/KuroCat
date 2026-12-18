cask "kurocat" do
  version "1.9.1"
  sha256 "ffdf1cb0124031950de4be58487a623f700e43c0f693fc7e5f836b1e877d1ecf"

  url "https://github.com/chanke17/KuroCat/releases/download/v#{version}/KuroCat-macOS-universal.zip"
  name "KuroCat"
  desc "Native Swift/CoreGraphics desktop keyboard pet mirroring real-time input"
  homepage "https://kurocat.cc/"

  livecheck do
    url :url
    strategy :github_latest
  end

  depends_on :macos

  app "KuroCat.app"

  zap trash: [
    "~/Library/Application Support/KuroCat",
    "~/Library/LaunchAgents/com.chanke.kurocat.plist",
    "~/Library/Preferences/com.chanke.kurocat.plist",
  ]
end
