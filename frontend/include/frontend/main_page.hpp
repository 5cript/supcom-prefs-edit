#pragma once

#include <nui/frontend/element_renderer.hpp>

#include <memory>

class MainPage
{
  public:
    MainPage();
    ~MainPage();
    MainPage(MainPage const&) = delete;
    MainPage(MainPage&&);
    MainPage& operator=(MainPage const&) = delete;
    MainPage& operator=(MainPage&&);

    Nui::ElementRenderer render();

    // Fetches the diff from the backend and populates the view.
    void reload();

    // Fills the path bar from the backend's config.json.
    void loadPaths();

    // Applies the staged operations (Phase 4 wires this to the backend).
    void commit();

  private:
    struct Implementation;
    std::unique_ptr<Implementation> impl_;
};
