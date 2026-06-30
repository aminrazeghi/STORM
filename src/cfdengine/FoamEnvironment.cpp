#include "FoamEnvironment.h"

#include "ShellRunner.h"


// TODO: implement the methods
FoamEnvironment FoamEnvironment::detect() {
	ShellRunner runner;

}

FoamEnvironment::Variant FoamEnvironment::variant() const {

}

QVersionNumber FoamEnvironment::version() const {
}

QString FoamEnvironment::foamEtcPath() const {

}

QString FoamEnvironment::foamAppBin() const {

}


bool FoamEnvironment::supportForFoamRun() const {
}

bool FoamEnvironment::supportForMultiRun() const {
}

bool FoamEnvironment::supportForFVModels() const {
}
