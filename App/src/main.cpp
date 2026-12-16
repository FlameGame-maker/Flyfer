#include "pch.h"
#include "DiligentPanel.hpp"

class MainFrame : public wxFrame {
public:
	MainFrame() : wxFrame(nullptr, wxID_ANY, "Flyfer", wxDefaultPosition, wxSize(1024, 768)) {
		auto* sizer = new wxBoxSizer(wxVERTICAL);
		auto* canvas = new wxDiligentCanvas(this);
		sizer->Add(canvas, 1, wxEXPAND);
		SetSizer(sizer);
		Layout();
	}
};

class SlicerApp : public wxApp
{
public:
	bool OnInit() override {
		auto* frame = new MainFrame();
		frame->Show(true);
		return true;
	}
};

wxIMPLEMENT_APP(SlicerApp);