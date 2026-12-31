# Contacts daemons

pearOS has no contactsd of its own yet. `launchd/` holds the jobs for Apple's `contactsd` and `AddressBookManager`, taken
from the owner's Mac (`macdeps/framework-resources.sh`, development only). Label, program path and Mach services are those of
the Mac's job plists. launchd skips a job whose program is not there, so an image without the Mac's files is not changed.

Without `contactsd`, Core Data in Contacts cannot reach its XPC store, `+[ABPerson builtInLabels]` is nil and Contacts dies.
